#include "Source/DSP/Dynamics/CompressorHistory.h"
#include "Source/GUI/Modules/CompressorPlotCache.h"
#include <cassert>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <random>
#include <thread>
using H=synthcat::dynamics::CompressorHistory;
using Cache=synthcat::gui::CompressorPlotCache;
using Clock=std::chrono::steady_clock;
float referenceFraction(const H::Bin& b,unsigned t) {
    const float v=t==0?std::max(b.input[0],b.input[1]):t==1?std::max(b.output[0],b.output[1]):std::min(b.gain[0],b.gain[1]);
    const float db=v>0.f?std::max(-240.f,static_cast<float>(std::log10(v))*20.f):-240.f;
    return std::clamp(-db/(t==2?24.f:60.f),0.f,1.f);
}
std::array<float,3> reference(const H::Bin& b) {
    return {referenceFraction(b,0),referenceFraction(b,1),referenceFraction(b,2)};
}
void equal(const H::Snapshot& a,const H::Snapshot& b,Cache& cache) {
    assert(a.count==b.count&&a.end==b.end&&a.secondsPerBin==b.secondsPerBin);
    for(unsigned i=0;i<a.count;++i) {
        assert(a.bins[i].input==b.bins[i].input&&a.bins[i].output==b.bins[i].output&&a.bins[i].gain==b.bins[i].gain);
        assert(cache.values(b,i)==reference(a.bins[i]));
    }
}
void pushBins(H& h,unsigned n,unsigned frames,unsigned& sequence) {
    for(unsigned i=0;i<n;++i) {
        const float v=static_cast<float>(++sequence%1000)/1000.f;
        for(unsigned j=0;j<frames;++j)h.push(v,-v*.5f,v*.4f,v*.2f,{static_cast<double>(v),static_cast<double>(v*.5f)});
    }
}
int main(int argc,char**) {
    H h; H::Snapshot full,cached,frozen; Cache cache; unsigned sequence=0;
    h.prepare(8000);
    std::mt19937 rng(732);
    for(unsigned step=0;step<1500;++step) {
        if(step==700){h.reset();}
        if(step==1000){h.prepare(96000);}
        const unsigned n=step%179==0?550u:static_cast<unsigned>(rng()%8);
        pushBins(h,n,step<1000?80u:960u,sequence);
        assert(h.read(full)&&h.read(cached,true));equal(full,cached,cache);
        assert(h.read(cached,true));equal(full,cached,cache);
        if(step%17==0)frozen=full;
        for(unsigned i=0;i<frozen.count;++i)assert(cache.values(frozen,i)==reference(frozen.bins[i]));
    }
    h.prepare(8000);sequence=0;cached={};std::atomic<bool> done{false};
    std::thread writer([&]{for(unsigned i=1;i<=18000;++i) {
        if(i%3000==0)h.reset();
        for(unsigned j=0;j<80;++j)h.push(static_cast<float>(i),static_cast<float>(2*i),static_cast<float>(3*i),static_cast<float>(4*i),{.5,.25});
    }done.store(true);});
    unsigned reads=0;
    do {if(h.read(cached,true)){++reads;for(unsigned i=0;i<cached.count;++i){const auto& b=cached.bins[i];assert(b.input[1]==2*b.input[0]&&b.output[0]==3*b.input[0]&&b.output[1]==4*b.input[0]&&b.gain[0]==.5f&&b.gain[1]==.25f);if(i)assert(b.input[0]==cached.bins[i-1].input[0]+1);}}}while(!done.load());
    writer.join();assert(h.read(cached,true)&&cached.count>0&&cached.bins[cached.count-1].input[0]==18000.f);
    std::cerr<<"Cached/full history, exact trace fractions, freeze, reset/rate, wrap and concurrent reads passed; successful concurrent reads="<<reads<<'\n';
    if(argc>1)return 0;
    h.prepare(8000);cached={};Cache benchmarkCache;pushBins(h,512,80,sequence);
    std::cout<<"batch,full_us,cached_us,full_plot_us,cached_plot_us\n"<<std::fixed<<std::setprecision(3);
    for(int batch=0;batch<12;++batch) {
        double tFull=0,tCached=0,tPlot=0,tPlotCached=0;double sumA=0,sumB=0;
        for(int frame=0;frame<1000;++frame) {
            pushBins(h,3,80,sequence);
            auto read=[&](bool reuse) {auto start=Clock::now();assert(h.read(reuse?cached:full,reuse));return std::chrono::duration<double,std::micro>(Clock::now()-start).count();};
            auto plot=[&](bool reuse) {auto start=Clock::now();double sum=0;const auto& snap=reuse?cached:full;
                for(unsigned trace=0;trace<3;++trace)for(unsigned i=snap.count-500;i<snap.count;++i)sum+=reuse?benchmarkCache.values(snap,i)[trace]:referenceFraction(snap.bins[i],trace);
                (reuse?sumB:sumA)+=sum;return std::chrono::duration<double,std::micro>(Clock::now()-start).count();};
            if((frame+batch)%2==0){tFull+=read(false);tCached+=read(true);tPlot+=plot(false);tPlotCached+=plot(true);}
            else {tCached+=read(true);tFull+=read(false);tPlotCached+=plot(true);tPlot+=plot(false);}
        }
        assert(sumA==sumB);
        std::cout<<batch<<','<<tFull/1000<<','<<tCached/1000<<','<<tPlot/1000<<','<<tPlotCached/1000<<'\n';
    }
}
