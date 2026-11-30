#include "../DSP/Limiter/StreamingOutputPeakGuard.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

using namespace synthcat::dsp;
using Dense=StreamingOutputPeakGuardImpl<false>;
using Sparse=StreamingOutputPeakGuard;
static unsigned checks=0,failures=0;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;if(failures<=20)std::cerr<<name<<'\n';}
}
static std::uint32_t rng=0x9e3779b9u;
static double noise()
{
    rng=rng*1664525u+1013904223u;
    return (static_cast<int>(rng>>16)-32768)/32768.;
}
template<unsigned F,unsigned H>
static void stages(double beta)
{
    peakdetail::InterpolationStage<F,H,false> a;
    peakdetail::InterpolationStage<F,H,true> b;
    a.prepare(beta);b.prepare(beta);
    check(a.coefficientsForAudit()==b.coefficientsForAudit(),"dense/sparse coefficient exact equality");
    for(unsigned i=0;i<30000;++i)
    {
        if(i%4093==0){a.reset();b.reset();}
        // Dense, short bursts, isolated nonzero values, long zero runs,
        // irregular reset and full-support wrap. Include signed zero.
        const unsigned k=i%4096;
        double x=k<1024?noise():k<1280?(k%7==0?noise():-0.):k==2048?1.:
                 k>=3800?noise()*static_cast<double>(std::numeric_limits<float>::max()):0.;
        auto y=a.process(x),z=b.process(x);
        if(y!=z&&failures<20)
        {
            std::cerr<<"F="<<F<<" H="<<H<<" frame="<<i<<" input="<<std::hexfloat<<x;
            for(unsigned phase=0;phase<F;++phase)
                std::cerr<<" phase "<<phase<<": "<<y[phase]<<" vs "<<z[phase];
            std::cerr<<std::defaultfloat<<'\n';
        }
        check(y==z,"sparse stage exact equality");
    }
}
// Sweep the exact beginning/end of support, especially the oldest
// sample omitted by the fractional convolution and a new nonzero on wrap.
template<unsigned F,unsigned H>
static void boundaries(double beta)
{
    peakdetail::InterpolationStage<F,H,false> a;
    peakdetail::InterpolationStage<F,H,true> b;
    a.prepare(beta);b.prepare(beta);
    for(unsigned gap=2*H-5;gap<=2*H+5;++gap)
    {
        a.reset();b.reset();
        for(unsigned i=0;i<4*H+16;++i)
        {
            const double x=i==0?1.:i==gap?-.75:0.;
            const auto y=a.process(x),z=b.process(x);
            check(y==z,"sparse support boundary exact equality");
        }
    }
}
using Sample=Sparse::Sample;
static std::vector<Sample> input(unsigned n,unsigned pattern)
{
    rng=0x9e3779b9u;
    std::vector<Sample> x(n);
    for(unsigned i=0;i<n;++i)
    {
        const double a=noise(),b=noise();
        const double scale=pattern==0?(i%701<70?1.5:.125):
                           pattern==1?(i%2048<128?2.:0.):
                           pattern==2?.01:1.;
        x[i]={static_cast<float>(a*scale),static_cast<float>(b*scale)};
    }
    return x;
}
template<class Guard>
static std::array<double,2> timeRun(Guard& g,unsigned block,unsigned channels,
                                     const std::vector<Sample>& x)
{
    using Clock=std::chrono::steady_clock;
    constexpr unsigned batch=256;
    g.prepare(channels,block,.8912509,.2);
    volatile double sink=0.;
    for(auto v:x)sink+=g.process(v[0],v[1]).audio[0];
    double total=0.,worst=0.;
    for(unsigned k=0;k<x.size();k+=batch)
    {
        const auto start=Clock::now();
        for(unsigned i=k;i<k+batch;++i)
            sink+=g.process(x[i][0],x[i][1]).audio[0];
        const double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/batch;
        total+=ns;worst=std::max(worst,ns);
    }
    check(std::isfinite(sink),"benchmark finite");
    return {total/(x.size()/batch),worst};
}
int main()
{
    stages<2,256>(3.);stages<4,16>(8.);
    boundaries<2,256>(3.);boundaries<4,16>(8.);
    auto a=std::make_unique<Dense>();
    auto b=std::make_unique<Sparse>();
    for(unsigned block:{128u,256u,512u,1024u})for(unsigned ch:{1u,2u})
        for(unsigned mode=0;mode<4;++mode)
        {
            const auto x=input(8193,mode);
            check(a->prepare(ch,block,.8912509,.2)&&b->prepare(ch,block,.8912509,.2),"prepare");
            const unsigned d=b->latencySamples();
            check(a->latencySamples()==d,"same delay");
            for(unsigned i=0;i<x.size()+d;++i)
            {
                const auto v=i<x.size()?x[i]:Sample{};
                const auto y=a->process(v[0],v[1]);
                const auto z=b->process(v[0],v[1]);
                check(y.valid==z.valid&&y.gain==z.gain&&y.audio==z.audio,"guard exact dense/sparse equality");
            }
        }
    if(failures!=0)
    {
        std::cerr<<checks<<" checks, "<<failures<<" failures before benchmark\n";
        return 1;
    }
    // Same process, same compiler/runner; ABBA reduces timing drift.
    // Timing diagnostic, never substitutes for the exact DSP gates.
    std::cout<<std::setprecision(10);
    std::cout<<"block,channels,pattern,dense_ns,sparse_ns,ratio,dense_worst_ns,sparse_worst_ns,sparse_mean_percent_192k,sparse_worst_percent_192k\n";
    for(unsigned block:{128u,256u,512u,1024u})for(unsigned ch:{1u,2u})
        for(unsigned mode:{0u,1u})
        {
            const auto x=input(16384,mode);
            const auto a1=timeRun(*a,block,ch,x),b1=timeRun(*b,block,ch,x);
            const auto b2=timeRun(*b,block,ch,x),a2=timeRun(*a,block,ch,x);
            const double da=(a1[0]+a2[0])*.5,db=(b1[0]+b2[0])*.5;
            const double dw=std::max(a1[1],a2[1]),sw=std::max(b1[1],b2[1]);
            std::cout<<block<<','<<ch<<','<<mode<<','<<da<<','<<db<<','<<db/da<<','
                     <<dw<<','<<sw<<','<<db*192000/1e7<<','<<sw*192000/1e7<<'\n';
        }
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
