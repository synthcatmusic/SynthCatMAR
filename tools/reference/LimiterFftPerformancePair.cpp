#include "Source/DSP/Limiter/VariableLookaheadScheduler.h"
#include "Source/DSP/Analysis/AnalysisCore.h"
#include "baseline/VariableLookaheadScheduler.h"
#include "baseline/AnalysisCore.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iomanip>
#include <memory>
#include <random>
#include <string>
using Clock=std::chrono::steady_clock;
unsigned long long checks=0;
void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
bool exact(double a,double b){return std::memcmp(&a,&b,sizeof a)==0;}
struct Result{double ms,checksum;};
template<class T> Result bank(double fs,const std::vector<double>& caps,bool automate){
    auto s=std::make_unique<T>();check(s->prepare(fs));double sum=0;
    const auto t=Clock::now();
    for(std::size_t i=0;i<caps.size();++i)sum+=s->process(caps[i],automate?20.*(i%103)/102.:5.).gain;
    return {std::chrono::duration<double,std::milli>(Clock::now()-t).count(),sum};
}
template<class T,class W> Result fft(unsigned n,W w,const std::vector<float>& x,int repeats){
    T s;check(s.prepare(n,48000.,w));double sum=0;
    const auto t=Clock::now();for(int i=0;i<repeats;++i){s.analyse(x.data(),n);sum+=s.magnitudesDb()[n/4];}
    return {std::chrono::duration<double,std::milli>(Clock::now()-t).count(),sum};
}
int main(int argc,char** argv){
    using A=baseline::dsp::VariableLookaheadScheduler;using B=synthcat::dsp::VariableLookaheadScheduler;
    using F=baseline::dsp::SpectrumAnalysis;using G=synthcat::dsp::SpectrumAnalysis;
    std::mt19937 rng(193);std::uniform_real_distribution<double> d(0.,1.);
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.}){
        auto a=std::make_unique<A>();auto b=std::make_unique<B>();check(a->prepare(fs)&&b->prepare(fs));
        for(int i=0;i<100000;++i){if(i==50000){a->reset();b->reset();} double cap=i%17==0?d(rng):1.;if(i%257==0)cap=-0.;if(i%509==0)cap=std::numeric_limits<double>::quiet_NaN();
            double ms=20.*d(rng);auto x=a->process(cap,ms);auto y=b->process(cap,ms);check(x.valid==y.valid&&exact(x.gain,y.gain));}
    }
    std::vector<float> samples(32768);for(auto& x:samples)x=static_cast<float>(2*d(rng)-1.);
    for(unsigned n:{1024u,2048u,4096u,8192u,16384u,32768u})for(unsigned w=0;w<4;++w){
        F a;G b;check(a.prepare(n,44100.,static_cast<baseline::dsp::AnalysisWindow>(w))&&b.prepare(n,44100.,static_cast<synthcat::dsp::AnalysisWindow>(w)));
        for(int pass=0;pass<4;++pass){std::vector<float> x(samples.begin(),samples.begin()+n);if(pass==1)std::fill(x.begin(),x.end(),0.f);if(pass==2){x[0]=std::numeric_limits<float>::quiet_NaN();x[1]=std::numeric_limits<float>::infinity();x[2]=-0.f;}if(pass==3)std::fill(x.begin(),x.end(),.5f);
            check(a.analyse(x.data(),n)&&b.analyse(x.data(),n));for(unsigned k=0;k<=n/2;++k)check(exact(a.magnitudesDb()[k],b.magnitudesDb()[k]));}
    }
    std::cerr<<checks<<" exact checks passed\n";
    if(argc>1&&std::string(argv[1])=="--verify-only")return 0;
    std::cout<<"kind,setting,scenario,pair,baseline_ms,candidate_ms,ratio\n"<<std::fixed<<std::setprecision(6);
    for(double fs:{48000.,96000.,192000.})for(int scenario=0;scenario<3;++scenario){std::vector<double> caps(262144);for(std::size_t i=0;i<caps.size();++i)caps[i]=scenario==0?1.:scenario==1?(i%17==0?d(rng):1.):d(rng);
        for(int j=0;j<4;++j){Result a,b;if(j==0||j==3){a=bank<A>(fs,caps,scenario==2);b=bank<B>(fs,caps,scenario==2);}else{b=bank<B>(fs,caps,scenario==2);a=bank<A>(fs,caps,scenario==2);}check(exact(a.checksum,b.checksum));std::cout<<"bank,"<<fs<<','<<scenario<<','<<j<<','<<a.ms<<','<<b.ms<<','<<b.ms/a.ms<<'\n';}}
    for(unsigned n:{1024u,4096u,8192u,32768u})for(int j=0;j<4;++j){Result a,b;const int reps=static_cast<int>(1048576/n);if(j==0||j==3){a=fft<F>(n,baseline::dsp::AnalysisWindow::Hann,samples,reps);b=fft<G>(n,synthcat::dsp::AnalysisWindow::Hann,samples,reps);}else{b=fft<G>(n,synthcat::dsp::AnalysisWindow::Hann,samples,reps);a=fft<F>(n,baseline::dsp::AnalysisWindow::Hann,samples,reps);}check(exact(a.checksum,b.checksum));std::cout<<"fft,"<<n<<",0,"<<j<<','<<a.ms<<','<<b.ms<<','<<b.ms/a.ms<<'\n';}
}
