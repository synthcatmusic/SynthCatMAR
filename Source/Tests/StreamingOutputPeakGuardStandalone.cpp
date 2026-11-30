#include "../DSP/Limiter/StreamingOutputPeakGuard.h"
#include "../DSP/Limiter/OutputPeakGuardResearch.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using synthcat::dsp::StreamingOutputPeakGuard;
using synthcat::dsp::OutputPeakGuardResearch;
using synthcat::dsp::LimiterPeakDetector;
using Sample=StreamingOutputPeakGuard::Sample;
constexpr double pi=3.1415926535897932384626433832795;
static unsigned checks=0,failures=0;
static double maxGainError=0.,maxAudioError=0.,maxExcess=-300.;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;if(failures<=20)std::cerr<<name<<'\n';}
}
static std::vector<Sample> stimulus(unsigned n,unsigned mode)
{
    std::vector<Sample> x(n);
    std::uint32_t s=0x9e3779b9u;
    for(unsigned i=0;i<n;++i)
    {
        s=s*1664525u+1013904223u;
        const float a=static_cast<float>(static_cast<int>(s>>16)-32768)/32768.f;
        s=s*1664525u+1013904223u;
        const float b=static_cast<float>(static_cast<int>(s>>16)-32768)/32768.f;
        if(mode==0)x[i]={a*.01f,b*.02f};
        else if(mode==1)x[i]={a*(i%512<128?2.f:.25f),b*(i%701<70?1.5f:.125f)};
        else if(mode==2)x[i]={static_cast<float>(1.2*std::sin(pi*.5*i+pi/4)),
                             static_cast<float>(.9*std::cos(2*pi*.493*i))};
        else if(i==0||i==n-1||i%127==0)x[i]={1.5f,-2.f};
    }
    return x;
}
static void compare(StreamingOutputPeakGuard& g,unsigned n,unsigned mode,unsigned channels,unsigned block)
{
    constexpr double ceiling=.8912509,margin=.2;
    const auto x=stimulus(n,mode);
    OutputPeakGuardResearch::Result ref;
    if(!OutputPeakGuardResearch::process(x,channels,block,ceiling,margin,ref))
    {check(false,"offline reference accepted");return;}
    check(g.prepare(channels,block,ceiling,margin),"prepare");
    const unsigned d=g.latencySamples();
    check(d==2*block+528,"exact delay");
    check(g.target()==ref.target,"same target");
    std::vector<Sample> output(n);
    for(unsigned i=0;i<n+d;++i)
    {
        const auto v=i<n?x[i]:Sample{};
        const auto f=g.process(v[0],v[1]);
        check(f.valid==(i>=d),"startup validity");
        if(i<d){check(f.audio==Sample{},"startup silence");continue;}
        const unsigned k=i-d;
        output[k]=f.audio;
        const double ge=std::abs(f.gain-ref.gain[k]);
        maxGainError=std::max(maxGainError,ge);
        check(ge<2e-12&&f.gain>=0.&&f.gain<=1.,"offline gain equivalence");
        for(unsigned ch=0;ch<2;++ch)
        {
            const double ae=std::abs(static_cast<double>(f.audio[ch])-ref.audio[k][ch]);
            maxAudioError=std::max(maxAudioError,ae);
            check(ae<2e-7,"offline float audio equivalence");
        }
        if(mode==0)check(f.gain==1.&&f.audio[0]==x[k][0]
                        &&f.audio[1]==(channels==2?x[k][1]:0.f),"quiet identity");
    }
    LimiterPeakDetector verify;
    double peak=0.;
    for(unsigned ch=0;ch<channels;++ch)
    {
        verify.prepare();
        for(unsigned i=0;i<n+528;++i)
            peak=std::max(peak,verify.process(i<n?output[i][ch]:0.f).truePeak);
    }
    check(peak<=g.target(),"actual float FIR ceiling");
    if(peak>0.)maxExcess=std::max(maxExcess,20*std::log10(peak/ceiling));
    g.reset();
    for(unsigned i=0;i<d;++i)check(!g.process(0.,0.).valid,"reset startup");
    const auto f=g.process(0.,0.);
    check(f.valid&&f.audio==Sample{}&&f.gain==1.,"reset silence");
}
static int benchmark(StreamingOutputPeakGuard& g)
{
    using Clock=std::chrono::steady_clock;
    constexpr unsigned batch=256,blocks=32;
    const auto x=stimulus(8192,1);
    volatile double sink=0.;
    std::cout<<"block,channels,mean_ns_per_frame,max_ns_per_frame,mean_percent_48k,mean_percent_192k,max_percent_192k\n";
    for(unsigned block:{128u,256u,512u,1024u})for(unsigned ch:{1u,2u})
    {
        if(!g.prepare(ch,block,.8912509,.2))return 1;
        for(unsigned i=0;i<x.size();++i)sink+=g.process(x[i][0],x[i][1]).audio[0];
        double sum=0.,worst=0.;
        for(unsigned k=0;k<blocks;++k)
        {
            const auto t=Clock::now();
            for(unsigned i=0;i<batch;++i)
            {
                const auto& v=x[k*batch+i];
                sink+=g.process(v[0],v[1]).audio[0];
            }
            const double ns=std::chrono::duration<double,std::nano>(Clock::now()-t).count()/batch;
            sum+=ns;worst=std::max(worst,ns);
        }
        const double mean=sum/blocks;
        std::cout<<block<<','<<ch<<','<<mean<<','<<worst<<','<<mean*48000/1e7<<','
                 <<mean*192000/1e7<<','<<worst*192000/1e7<<'\n';
    }
    return std::isfinite(sink)?0:1;
}
int main(int argc,char** argv)
{
    auto g=std::make_unique<StreamingOutputPeakGuard>();
    if(argc==2&&std::string(argv[1])=="--benchmark")return benchmark(*g);
    check(!g->process(1.,1.).valid,"unprepared invalid");
    for(unsigned block:{128u,256u,512u,1024u})
    {
        compare(*g,4099,0,2,block);
        compare(*g,8193,1,2,block);
        compare(*g,3073,2,1,block);
        compare(*g,block+1,3,2,block);
        compare(*g,1,3,1,block);
        compare(*g,block-1,3,2,block);
    }
    check(g->prepare(1,128,1.,0.),"valid config");
    const unsigned d=g->latencySamples();
    check(!g->prepare(2,129,1.,0.)&&g->latencySamples()==d,"invalid preserves config");
    check(!g->prepare(2,128,0.,0.),"invalid ceiling");
    check(!g->prepare(2,128,1.,std::numeric_limits<double>::quiet_NaN()),"invalid margin");
    for(unsigned i=0;i<d+32;++i)
    {
        const auto f=g->process(std::numeric_limits<float>::quiet_NaN(),
                                std::numeric_limits<float>::infinity());
        check(f.audio==Sample{},"nonfinite sanitized");
    }
    std::cout<<std::setprecision(17)<<"max_gain_error="<<maxGainError
             <<" max_audio_error="<<maxAudioError<<" max_FIR_excess_db="<<maxExcess
             <<" object_bytes="<<sizeof(StreamingOutputPeakGuard)<<'\n';
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
