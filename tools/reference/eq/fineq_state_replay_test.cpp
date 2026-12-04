#include "Source/DSP/EQ/StaticBiquad.h"
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
namespace {
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
// Research only: one owner, one actual slot-input lane. No audio-thread
// publication or realtime guarantee. Replay into a freshly prepared section.
template<std::size_t Capacity> struct History {
    std::array<double,Capacity> data{};
    std::size_t cursor=0,count=0;
    void push(double x) noexcept {data[cursor]=std::isfinite(x)?x:0.;cursor=(cursor+1)%Capacity;count=std::min(count+1,Capacity);}
    void reset() noexcept {cursor=count=0;}
    template<class F> std::size_t replay(std::size_t requested,F&& f) const noexcept {
        const auto n=std::min(requested,count);auto i=(cursor+Capacity-n)%Capacity;
        for(std::size_t j=0;j<n;++j){f(data[i]);i=(i+1)%Capacity;}return n;
    }
};
constexpr double pi=3.14159265358979323846;
struct Result {double worst=0.,sum=0.;unsigned cases=0;void add(double error){worst=std::max(worst,error);sum+=error;++cases;}};
}
int main(){
    History<7> tiny;ck(tiny.replay(9,[](double){std::abort();})==0);
    for(int i=0;i<20;++i)tiny.push(i);
    int v=13;ck(tiny.replay(99,[&](double x){ck(x==v++);})==7);ck(v==20);
    v=17;ck(tiny.replay(3,[&](double x){ck(x==v++);})==3);tiny.reset();ck(tiny.count==0);tiny.push(NAN);ck(tiny.replay(1,[](double x){ck(x==0.);})==1);
    constexpr double fs=48000.;constexpr unsigned past=96000,probe=960;
    constexpr std::array<unsigned,4> lengths{0,2400,12000,48000};
    auto history=std::make_unique<History<48000>>();std::array<Result,4> stats{};std::array<Result,4> difficult{};
    unsigned scenarios=0,improved=0,worse=0;double worstCold=0.,worstReplay=0.;
    for(auto shape:{Shape::bell,Shape::lowShelf,Shape::highShelf})for(double hz:{10.,100.,1000.,10000.})for(double q:{.707,10.,30.})for(double gain:{-12.,12.})for(unsigned kind=0;kind<3;++kind){
        Coeff coeff;ck(design(fs,{shape,hz,gain,q,1.},coeff));Section oracle;ck(oracle.set(coeff));history->reset();
        unsigned rng=1234567;auto signal=[&](unsigned i){const double t=i/fs;rng=1664525u*rng+1013904223u;
            const double n=(double(rng)/4294967295.-.5)*.12;
            const double tone=.12*std::sin(2*pi*hz*t);
            if(kind==0)return tone;
            if(kind==1)return tone+.07*std::cos(2*pi*137.*t)+n;
            return i<past-1200?tone:0.;};
        // The reference has two seconds of actual past input, not an infinite history.
        for(unsigned i=0;i<past;++i){const auto x=signal(i);history->push(x);ck(std::isfinite(oracle.process(x)));}
        std::array<Section,4> candidates{};for(unsigned j=0;j<candidates.size();++j){ck(candidates[j].set(coeff));ck(history->replay(lengths[j],[&](double x){candidates[j].process(x);})==lengths[j]);}
        std::array<double,4> errors{};for(unsigned i=0;i<probe;++i){const double x=signal(past+i),y=oracle.process(x);for(unsigned j=0;j<candidates.size();++j){const auto z=candidates[j].process(x);ck(std::isfinite(z)&&std::isfinite(y));errors[j]=std::max(errors[j],std::abs(z-y));}}
        for(unsigned j=0;j<errors.size();++j){stats[j].add(errors[j]);if(shape==Shape::bell&&hz<=100.&&q>=10.)difficult[j].add(errors[j]);}
        if(errors[3]+1e-12<errors[0])++improved;else if(errors[3]>errors[0]+1e-12)++worse;
        worstCold=std::max(worstCold,errors[0]);worstReplay=std::max(worstReplay,errors[3]);++scenarios;
    }
    ck(scenarios==216);ck(worstReplay<worstCold);ck(improved>0);
    // Exact oracle when all prior input fits the replay window, including wrap.
    Coeff c;ck(design(fs,{Shape::bell,10.,12.,30.,1.},c));Section a,b;ck(a.set(c)&&b.set(c));history->reset();
    for(unsigned i=0;i<48000;++i){double x=.2*std::sin(2*pi*10.*i/fs);history->push(x);a.process(x);}ck(history->replay(48000,[&](double x){b.process(x);})==48000);
    for(unsigned i=0;i<4096;++i){const double x=.1*std::cos(2*pi*10.*i/fs);ck(a.process(x)==b.process(x));}
    std::cout<<std::setprecision(9)<<"scenarios "<<scenarios<<"; 1s replay improved "<<improved<<", worsened "<<worse<<'\n';
    for(unsigned j=0;j<lengths.size();++j)std::cout<<"history ms "<<1000.*lengths[j]/fs<<" all mean/max "<<stats[j].sum/stats[j].cases<<'/'<<stats[j].worst<<" difficult mean/max "<<difficult[j].sum/difficult[j].cases<<'/'<<difficult[j].worst<<'\n';
    // Single-thread cost of replaying 24 stereo lanes (48 sections). Not a callback budget guarantee.
    for(unsigned n:{2400u,12000u,48000u}){std::array<double,7> times{};double sink=0.;for(auto& time:times){auto start=std::chrono::steady_clock::now();for(unsigned lane=0;lane<48;++lane){Section section;ck(section.set(c));history->replay(n,[&](double x){sink+=section.process(x);});}time=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();}std::sort(times.begin(),times.end());ck(std::isfinite(sink));std::cout<<"48 lanes replay "<<1000.*n/fs<<" ms median "<<times[3]<<" ms max "<<times.back()<<" ms memory "<<48ull*n*sizeof(double)<<" bytes\n";}
    std::cout<<checks<<" checks passed\n";
}
