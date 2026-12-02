#include "Source/DSP/Analysis/AnalysisCore.h"
#include "Source/DSP/Limiter/LimiterHistory.h"
#include "baseline/AnalysisCore.h"
#include <chrono>
#include <iostream>
#include <random>
#include <thread>
#include <memory>
#include <cstdlib>
#include <string>
#include <limits>
using Clock=std::chrono::steady_clock;
using A=baseline::dsp::SpectrumAnalysis;using B=synthcat::dsp::SpectrumAnalysis;
using H=synthcat::dsp::LimiterHistory;
unsigned long long checks=0;
void check(bool v){++checks;if(!v){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
bool equal(const H::Bin& a,const H::Bin& b){return a.inputPeak==b.inputPeak&&a.outputPeak==b.outputPeak&&a.limiterGain==b.limiterGain&&a.guardGain==b.guardGain&&a.totalGain==b.totalGain&&a.wetOutputPeak==b.wetOutputPeak&&a.ceilingMin==b.ceilingMin&&a.ceilingMax==b.ceilingMax&&a.lastTotalGain==b.lastTotalGain&&a.flags==b.flags;}
void verify(){
 A a;B b;std::mt19937 rng(9123);std::uniform_real_distribution<float>d(-2,2);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned n:{1024u,2048u,4096u,8192u,16384u,32768u})for(unsigned w=0;w<4;++w){
  check(a.prepare(n,fs,static_cast<baseline::dsp::AnalysisWindow>(w))&&b.prepare(n,fs,static_cast<synthcat::dsp::AnalysisWindow>(w)));
  std::vector<float>x(n);for(int frame=0;frame<4;++frame){for(unsigned j=0;j<n;++j)x[j]=frame==0?0.f:frame==1?d(rng):frame==2?std::numeric_limits<float>::max()*0.1f*d(rng):static_cast<float>(std::sin(6.283185307179586*j*17.37/n));x[0]=std::numeric_limits<float>::quiet_NaN();x[1]=std::numeric_limits<float>::infinity();x[2]=-0.f;
  check(a.analyse(x.data(),n)&&b.analyse(x.data(),n));for(unsigned k=0;k<=n/2;++k)check(a.magnitudesDb()[k]==b.magnitudesDb()[k]);}}
 std::cerr<<checks<<" exact FFT checks passed\n";
 auto h=std::make_unique<H>();auto full=std::make_unique<H::Snapshot>();auto inc=std::make_unique<H::Snapshot>();
 h->prepare(48000.);for(unsigned i=0;i<3200;++i){if(i==2500)h->reset();if(i==2900)h->prepare(96000.);unsigned n=i>=2900?480:240;for(unsigned j=0;j<n;++j)h->push(static_cast<float>(i+1),.5f,.5,.75,.375,.25f,.8f,i%7?1u:4u);if(i%3==0||i%11==0){check(h->read(*full)&&h->read(*inc,true));check(full->count==inc->count&&full->end==inc->end&&full->secondsPerBin==inc->secondsPerBin);for(unsigned k=0;k<full->count;++k)check(equal(full->bins[k],inc->bins[k]));check(h->read(*inc,true));}}
 std::cerr<<checks<<" cumulative deterministic checks passed\n";
 h->prepare(48000.);std::atomic<bool> done{false};std::thread writer([&]{for(unsigned i=1;i<=6000;++i){if(i%997==0)h->reset();for(unsigned j=0;j<240;++j)h->push(static_cast<float>(i),static_cast<float>(i)*2,.5,.5,.25,static_cast<float>(i)*.5f,.5f,2u);}done.store(true);});inc->count=0;unsigned snapshots=0;do{if(h->read(*inc,true)){++snapshots;for(unsigned k=0;k<inc->count;++k){const auto& v=inc->bins[k];check(v.outputPeak==v.inputPeak*2&&v.wetOutputPeak==v.inputPeak*.5f&&v.totalGain==.25f&&v.flags==2u);if(k)check(v.inputPeak==inc->bins[k-1].inputPeak+1);}}}while(!done.load());writer.join();check(h->read(*inc,true)&&inc->count>0&&inc->bins[inc->count-1].inputPeak==6000.f);std::cerr<<snapshots<<" successful concurrent snapshots\n";
}
template<class T> double bench(unsigned n,const std::vector<float>&x,int repeats,double&sum){T f;f.prepare(n,48000);for(int i=0;i<5;++i)f.analyse(x.data(),n);const auto t=Clock::now();for(int i=0;i<repeats;++i){f.analyse(x.data(),n);sum+=f.magnitudesDb()[static_cast<unsigned>(i)% (n/2+1)];}return std::chrono::duration<double,std::micro>(Clock::now()-t).count()/repeats;}
double hist(bool reuse,double& sum){auto h=std::make_unique<H>();auto s=std::make_unique<H::Snapshot>();h->prepare(48000);for(unsigned i=0;i<2048*240;++i)h->push(.5,.2,.4,.5,.2);h->read(*s,reuse);double elapsed=0.;for(unsigned i=0;i<1000;++i){for(unsigned j=0;j<720;++j)h->push(.6,.3,.5,.7,.35);auto t=Clock::now();check(h->read(*s,reuse));elapsed+=std::chrono::duration<double,std::micro>(Clock::now()-t).count();sum+=s->bins[i%2048].inputPeak;}return elapsed/1000.;}
int main(int argc,char**argv){verify();std::cerr<<checks<<" checks passed (concurrent count varies)\n";if(argc>1&&std::string(argv[1])=="--verify-only")return 0;std::cout<<"case,size,pair,base_us,candidate_us,ratio\n";for(unsigned n:{1024u,2048u,4096u,8192u,16384u,32768u}){std::vector<float>x(n);std::mt19937 rng(5);std::uniform_real_distribution<float>d(-1,1);for(auto&v:x)v=d(rng);for(int i=0;i<6;++i){double sa=0,sb=0,a,b;int r=static_cast<int>(524288/n);if(i%2==0){a=bench<A>(n,x,r,sa);b=bench<B>(n,x,r,sb);}else{b=bench<B>(n,x,r,sb);a=bench<A>(n,x,r,sa);}check(sa==sb);std::cout<<"FFT,"<<n<<','<<i<<','<<a<<','<<b<<','<<b/a<<'\n';}}for(int i=0;i<6;++i){double sa=0,sb=0,a,b;if(i%2==0){a=hist(false,sa);b=hist(true,sb);}else{b=hist(true,sb);a=hist(false,sa);}check(sa==sb);std::cout<<"history,2048,"<<i<<','<<a<<','<<b<<','<<b/a<<'\n';}}
