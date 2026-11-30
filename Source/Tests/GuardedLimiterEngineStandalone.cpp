#include "../DSP/Limiter/GuardedLimiterEngine.h"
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

using namespace synthcat::dsp;
using Sample=std::array<float,2>;
static unsigned checks=0,failures=0;
static double maxGainError=0.,maxAudioError=0.,maxExcess=-300.;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;if(failures<=20)std::cerr<<name<<'\n';}
}
constexpr double pi=3.1415926535897932384626433832795;
constexpr unsigned N=4099;
constexpr std::array<double,6> rates{44100,48000,88200,96000,176400,192000};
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
        else if(i%127==0||i==n-1)x[i]={1.5f,-2.f};
    }
    return x;
}
static GuardedLimiterEngine::Config config(double rate,unsigned mode)
{
    GuardedLimiterEngine::Config c;
    c.limiter.sampleRate=rate;
    c.limiter.channels=mode==0?1:2;
    c.limiter.lookahead=mode==0?0:mode==3?4096:static_cast<unsigned>(std::llround(rate*.005));
    c.limiter.ceilingDb=mode==2?-3.:-1.;
    c.limiter.releaseMs=mode==1?5.:150.;
    c.limiter.stereoLink=mode==1?.5:1.;
    c.guardBlock=128u<<mode;
    c.marginDb=.2;
    return c;
}
static void compare(GuardedLimiterEngine& engine,LimiterEngine& bare,double rate,unsigned mode,bool dump)
{
    const auto c=config(rate,mode);
    const auto x=stimulus(N,mode);
    if(!engine.prepare(c)||!bare.prepare(c.limiter)){check(false,"prepare");return;}
    const unsigned d=engine.latencySamples(),l=bare.latencySamples();
    check(d==l+2*c.guardBlock+528,"exact composite latency");
    std::vector<Sample> intermediate(N),output(N);
    std::vector<std::array<double,2>> gains(N);
    for(unsigned i=0;i<N+l;++i)
    {
        const auto v=i<N?x[i]:Sample{};
        const auto f=bare.process(v[0],v[1]);
        if(f.valid){intermediate[i-l]=f.audio;gains[i-l]=f.gain;}
    }
    OutputPeakGuardResearch::Result ref;
    if(!OutputPeakGuardResearch::process(intermediate,c.limiter.channels,c.guardBlock,
                                        bare.sampleCeiling(),c.marginDb,ref))
    {check(false,"offline reference");return;}
    // For this comparison both streams stop at exactly N original frames:
    // the bare engine outputs zero for the subsequent zero input frames.
    check(engine.reconstructionTarget()==ref.target,"same target");
    for(unsigned i=0;i<N+d;++i)
    {
        const auto v=i<N?x[i]:Sample{};
        const auto f=engine.process(v[0],v[1]);
        check(f.valid==(i>=d),"startup validity");
        if(i<d){check(f.audio==Sample{},"startup silence");continue;}
        const unsigned k=i-d;
        output[k]=f.audio;
        const double ge=std::abs(f.guardGain-ref.gain[k]);
        maxGainError=std::max(maxGainError,ge);
        check(ge<2e-12&&f.guardGain>=0.&&f.guardGain<=1.,"guard gain reference");
        check(f.limiterGain==gains[k],"aligned limiter telemetry");
        for(unsigned ch=0;ch<2;++ch)
        {
            const double ae=std::abs(static_cast<double>(f.audio[ch])-ref.audio[k][ch]);
            maxAudioError=std::max(maxAudioError,ae);
            check(ae<2e-7,"offline audio reference");
            check(f.totalGain[ch]==f.limiterGain[ch]*f.guardGain&&f.totalGain[ch]>=0.
                  &&f.totalGain[ch]<=1.,"total gain telemetry");
            if(ch<c.limiter.channels)
                check(std::abs(static_cast<double>(f.audio[ch])-x[k][ch]*f.totalGain[ch])<2e-7,
                      "aligned original multiplication");
            else check(f.audio[ch]==0.f,"unused channel silence");
        }
        if(mode==0)check(f.audio[0]==x[k][0]&&f.totalGain[0]==1.,"quiet identity");
        if(c.limiter.stereoLink==1.)check(f.totalGain[0]==f.totalGain[1],"linked gain equality");
        if(dump)std::cout<<rate<<','<<mode<<','<<k<<','<<engine.reconstructionTarget()<<','
                         <<intermediate[k][0]<<','<<intermediate[k][1]<<','<<f.audio[0]<<','
                         <<f.audio[1]<<'\n';
    }
    LimiterPeakDetector verify;
    double peak=0.;
    for(unsigned ch=0;ch<c.limiter.channels;++ch)
    {
        verify.prepare();
        for(unsigned i=0;i<N+528;++i)
            peak=std::max(peak,verify.process(i<N?output[i][ch]:0.f).truePeak);
    }
    check(peak<=engine.reconstructionTarget(),"actual float FIR target");
    if(peak>0.)maxExcess=std::max(maxExcess,20*std::log10(peak/engine.reconstructionTarget()));
    engine.reset();
    for(unsigned i=0;i<d;++i)check(!engine.process(0.,0.).valid,"reset exact delay");
    const auto f=engine.process(0.,0.);
    check(f.valid&&f.audio==Sample{}&&f.totalGain==std::array<double,2>{1.,1.},"reset unity silence");
}

// Trim modulation is applied at the primary-output stage. Compare against
// an explicitly modulated bare limiter followed by the offline guard.
static void trimModulation(GuardedLimiterEngine& engine,LimiterEngine& bare)
{
    auto c=config(48000.,1);
    const auto x=stimulus(N,1);
    if(!engine.prepare(c)||!bare.prepare(c.limiter)){check(false,"trim prepare");return;}
    const unsigned d=engine.latencySamples(),l=bare.latencySamples();
    auto trim=[](unsigned i){return .0625+.9375*(.5+.5*std::sin(.019*i));};
    std::vector<Sample> intermediate(N),output(N);
    for(unsigned i=0;i<N+l;++i)
    {
        const auto v=i<N?x[i]:Sample{};
        const auto f=bare.process(v[0],v[1]);
        if(f.valid)
            for(unsigned ch=0;ch<2;++ch)
                intermediate[i-l][ch]=static_cast<float>(f.audio[ch]*trim(i));
    }
    OutputPeakGuardResearch::Result ref;
    if(!OutputPeakGuardResearch::process(intermediate,2,c.guardBlock,
                                        bare.sampleCeiling(),c.marginDb,ref))
    {check(false,"trim offline reference");return;}
    for(unsigned i=0;i<N+d;++i)
    {
        const auto v=i<N?x[i]:Sample{};
        const auto f=engine.process(v[0],v[1],trim(i));
        check(f.valid==(i>=d),"trim latency");
        if(f.valid)
        {
            const unsigned k=i-d;
            output[k]=f.audio;
            check(std::abs(f.guardGain-ref.gain[k])<2e-12,"trim guard gain");
            for(unsigned ch=0;ch<2;++ch)
                check(std::abs(static_cast<double>(f.audio[ch])-ref.audio[k][ch])<2e-7,"trim audio reference");
        }
    }
    LimiterPeakDetector verify;
    for(unsigned ch=0;ch<2;++ch)
    {
        verify.prepare();
        double peak=0.;
        for(unsigned i=0;i<N+528;++i)
            peak=std::max(peak,verify.process(i<N?output[i][ch]:0.f).truePeak);
        check(peak<=engine.reconstructionTarget(),"modulated trim FIR target");
    }
}

// Deliberate abrupt ceiling changes, faster than the host's 20 ms ramp.
// Verify the reconstructed emitted waveform against the request for the
// corresponding original sample (including detector reconstruction delay).
static void dynamicCeiling(GuardedLimiterEngine& engine,LimiterEngine& bare)
{
    constexpr unsigned size=8193;
    for(double rate:rates)for(unsigned mode:{1u,2u,3u})
    {
        auto c=config(rate,mode);
        const auto x=stimulus(size,mode);
        if(!engine.prepare(c)||!bare.prepare(c.limiter)){check(false,"dynamic prepare");continue;}
        const unsigned d=engine.latencySamples(),l=bare.latencySamples();
        const float initial=bare.sampleCeiling();
        const auto cap=[&](unsigned i){
            if(i>=size)i=size-1;
            if(i<400)return initial;
            return i%1031<203?.0631f:i%1031<550?.25f:i%1031<803?1.f:.5f;
        };
        std::vector<Sample> out(size);
        for(unsigned i=0;i<size+d;++i)
        {
            if(i%127==0)
            {
                const double ms=i%254==0?5.:2000.;
                const double link=i%381==0?0.:1.;
                check(engine.setRecovery(ms,link)&&bare.setRecovery(ms,link),"dynamic recovery update");
            }
            const auto v=i<size?x[i]:Sample{};
            const auto p=bare.process(v[0],v[1],cap(i));
            const auto f=engine.process(v[0],v[1],1.,cap(i));
            check(p.valid==(i>=l)&&f.valid==(i>=d),"dynamic latency");
            if(p.valid)
            {
                check(p.ceiling==cap(i-l),"primary ceiling aligned");
                for(unsigned ch=0;ch<2;++ch)
                {
                    check(std::abs(p.audio[ch])<=p.ceiling,"primary sample ceiling");
                    // independently relate gain to delayed sample, including
                    // strict cap and clamp (no clamp may hide a scheduler error).
                    if(i-l<size)
                        check(std::abs(static_cast<double>(x[i-l][ch])*p.gain[ch])<=p.ceiling+1e-12,
                              "dynamic primary cap alignment");
                }
            }
            if(f.valid)
            {
                out[i-d]=f.audio;
                for(unsigned ch=0;ch<2;++ch)
                    check(std::isfinite(f.audio[ch])&&f.totalGain[ch]>=0.&&f.totalGain[ch]<=1.,"dynamic finite gain");
            }
        }
        LimiterPeakDetector verify;
        const double margin=std::pow(10.,-c.marginDb/20.);
        for(unsigned ch=0;ch<2;++ch)
        {
            verify.prepare();
            for(unsigned i=0;i<size+LimiterPeakDetector::flushSamples;++i)
            {
                const auto peak=verify.process(i<size?out[i][ch]:0.f).truePeak;
                const auto target=i<LimiterPeakDetector::delaySamples?initial:cap(i-LimiterPeakDetector::delaySamples);
                check(peak<=target*margin,"dynamic reconstructed grid ceiling");
            }
        }
    }
}

static void variableLookaheadComposite(GuardedLimiterEngine& engine,LimiterEngine& bare)
{
    constexpr unsigned size=8193;
    for(double rate:rates)
    {
        auto c=config(rate,1);c.limiter.variableLookahead=true;
        const auto x=stimulus(size,2);
        if(!engine.prepare(c)||!bare.prepare(c.limiter)){check(false,"variable composite prepare");continue;}
        const unsigned l=264+static_cast<unsigned>(std::llround(rate*.020));
        const unsigned d=l+2*c.guardBlock+528;
        check(bare.latencySamples()==l&&engine.latencySamples()==d,"variable composite fixed reserve");
        const auto look=[](unsigned i){return i%1013<300?0.:i%1013<600?20.:5.3;};
        std::vector<Sample> intermediate(size),out(size);
        for(unsigned i=0;i<size+l;++i)
        {
            const auto v=i<size?x[i]:Sample{};
            const auto p=bare.process(v[0],v[1],0.f,look(i));
            check(p.valid==(i>=l),"variable primary validity");
            if(p.valid)
            {
                intermediate[i-l]=p.audio;
                for(unsigned ch=0;ch<2;++ch)
                    check(std::abs(x[i-l][ch]*p.gain[ch])<=p.ceiling+1e-12,"variable primary gain cap");
            }
        }
        OutputPeakGuardResearch::Result ref;
        if(!OutputPeakGuardResearch::process(intermediate,2,c.guardBlock,bare.sampleCeiling(),c.marginDb,ref))
        {check(false,"variable offline reference");continue;}
        for(unsigned i=0;i<size+d;++i)
        {
            const auto v=i<size?x[i]:Sample{};
            const auto f=engine.process(v[0],v[1],1.,0.f,look(i));
            check(f.valid==(i>=d),"variable composite validity");
            if(f.valid)
            {
                const unsigned k=i-d;
                out[k]=f.audio;
                check(std::abs(f.guardGain-ref.gain[k])<2e-12,"variable guard equivalence");
                for(unsigned ch=0;ch<2;++ch)
                    check(std::abs(static_cast<double>(f.audio[ch])-ref.audio[k][ch])<2e-7,"variable audio equivalence");
            }
        }
        LimiterPeakDetector verify;
        for(unsigned ch=0;ch<2;++ch)
        {
            verify.prepare();
            double peak=0.;
            for(unsigned i=0;i<size+LimiterPeakDetector::flushSamples;++i)
                peak=std::max(peak,verify.process(i<size?out[i][ch]:0.f).truePeak);
            check(peak<=engine.reconstructionTarget(),"variable output FIR target");
        }
    }
}

static int benchmark(GuardedLimiterEngine& e,bool variable=false)
{
    using Clock=std::chrono::steady_clock;
    const auto x=stimulus(8192,1);
    volatile double sink=0.;
    std::cout<<"rate,block,channels,callback_frames,latency,mean_budget_pct,max_budget_pct,over_budget_blocks\n";
    for(double rate:rates)for(unsigned b:{128u,256u,512u,1024u})
        for(unsigned ch:{1u,2u})for(unsigned batch:{64u,256u,1024u})
        {
            auto c=config(rate,1);c.guardBlock=b;c.limiter.channels=ch;
            c.limiter.variableLookahead=variable;
            if(!e.prepare(c))return 1;
            for(auto v:x)sink+=e.process(v[0],v[1]).audio[0];
            double sum=0.,worst=0.;unsigned over=0;
            for(unsigned k=0;k<x.size();k+=batch)
            {
                const auto t=Clock::now();
                for(unsigned i=k;i<k+batch;++i)
                    sink+=e.process(x[i][0],x[i][1]).audio[0];
                const double pct=std::chrono::duration<double>(Clock::now()-t).count()*rate/batch*100.;
                sum+=pct;worst=std::max(worst,pct);if(pct>100.)++over;
            }
            std::cout<<rate<<','<<b<<','<<ch<<','<<batch<<','<<e.latencySamples()<<','
                     <<sum/(x.size()/batch)<<','<<worst<<','<<over<<'\n';
        }
    return std::isfinite(sink)?0:1;
}

int main(int argc,char** argv)
{
    auto e=std::make_unique<GuardedLimiterEngine>();
    auto bare=std::make_unique<LimiterEngine>();
    if(argc==2&&std::string(argv[1])=="--benchmark")return benchmark(*e);
    if(argc==2&&std::string(argv[1])=="--benchmark-variable")return benchmark(*e,true);
    const bool dump=argc==2&&std::string(argv[1])=="--dump";
    std::cout<<std::setprecision(17);
    check(!e->process(1.,1.).valid,"unprepared invalid");
    for(double r:rates)for(unsigned m=0;m<4;++m)compare(*e,*bare,r,m,dump);
    if(dump)return failures?1:0;
    trimModulation(*e,*bare);
    dynamicCeiling(*e,*bare);
    variableLookaheadComposite(*e,*bare);
    auto c=config(48000.,1);
    check(e->prepare(c),"valid config");
    const auto d=e->latencySamples();
    c.guardBlock=129;
    check(!e->prepare(c)&&e->latencySamples()==d,"invalid guard preserves config");
    c=config(48000.,1);c.limiter.ceilingDb=1.;
    check(!e->prepare(c)&&e->latencySamples()==d,"invalid limiter preserves config");
    e->reset();
    for(unsigned i=0;i<d+32;++i)
    {
        const auto f=e->process(std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity());
        check(f.audio==Sample{},"nonfinite input sanitized");
    }
    std::cout<<"max_gain_error="<<maxGainError<<" max_audio_error="<<maxAudioError
             <<" max_FIR_excess_relative_target_db="<<maxExcess<<" object_bytes="<<sizeof(GuardedLimiterEngine)<<'\n';
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
