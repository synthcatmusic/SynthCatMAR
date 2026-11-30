#include "../DSP/Limiter/LimiterEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using synthcat::dsp::LimiterEngine;
static unsigned checks=0,failures=0;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;if(failures<=20)std::cerr<<name<<'\n';}
}
constexpr unsigned N=4096;
constexpr std::array<double,6> rates{44100,48000,88200,96000,176400,192000};
static std::array<float,2> stimulus(unsigned i,std::uint32_t& s)
{
    if(i>=N)return {};
    s=s*1664525u+1013904223u;
    const auto l=static_cast<int>(s>>16)-32768;
    s=s*1664525u+1013904223u;
    const auto r=static_cast<int>(s>>16)-32768;
    return {static_cast<float>(l)/32768.f*(i%512<128?2.f:.25f),
            static_cast<float>(r)/32768.f*(i%701<70?1.5f:.125f)};
}
static LimiterEngine::Config config(double rate,unsigned mode)
{
    LimiterEngine::Config c;
    c.sampleRate=rate;
    c.channels=mode==0?1:2;
    c.lookahead=mode==0?0:mode==1?static_cast<unsigned>(std::llround(rate*.005)):4096;
    c.ceilingDb=mode==0?-1.:mode==1?-3.:-.3;
    c.releaseMs=mode==0?5.:mode==1?100.:2000.;
    c.stereoLink=mode==0?0.:mode==1?.5:1.;
    return c;
}
int main(int argc,char** argv)
{
    auto e=std::make_unique<LimiterEngine>();
    if(argc==2&&std::string(argv[1])=="--dump")
    {
        std::cout<<std::setprecision(17);
        for(double rate:rates)for(unsigned mode=0;mode<3;++mode)
        {
            const auto c=config(rate,mode);
            if(!e->prepare(c))return 2;
            const unsigned total=N+e->latencySamples()+528;
            std::uint32_t seed=0x9e3779b9u;
            for(unsigned i=0;i<total;++i)
            {
                const auto x=stimulus(i,seed);const auto f=e->process(x[0],x[1]);
                std::cout<<rate<<','<<mode<<','<<i<<','<<f.valid<<','<<f.audio[0]<<','
                         <<f.audio[1]<<','<<f.gain[0]<<','<<f.gain[1]<<'\n';
            }
        }
        return 0;
    }
    check(!e->process(1.,1.).valid,"unprepared invalid");
    for(double rate:rates)for(unsigned mode=0;mode<3;++mode)
    {
        const auto c=config(rate,mode);
        check(e->prepare(c),"valid prepare");
        const auto d=e->latencySamples();
        check(d==264+c.lookahead,"exact latency");
        check(e->sampleCeiling()>0.&&e->sampleCeiling()<=std::pow(10.,c.ceilingDb/20.),"representable ceiling");
        // Quiet exact delayed identity and channel handling.
        for(unsigned i=0;i<d+128;++i)
        {
            const float x=i<128?static_cast<float>(static_cast<int>(i)-64)/1024.f:0.f;
            const auto f=e->process(x,-x);
            const float expected=i<d?0.f:static_cast<float>(static_cast<int>(i-d)-64)/1024.f;
            check(f.valid==(i>=d),"startup validity");
            check(f.audio[0]==expected&&f.audio[1]==(c.channels==2?-expected:0.f),"quiet delayed identity");
            check(f.gain==std::array<double,2>{1.,1.},"quiet unity gain");
        }
        e->reset();
        std::uint32_t seed=0x9e3779b9u;
        std::vector<std::array<float,2>> input;
        const unsigned total=N+d+528;
        for(unsigned i=0;i<total;++i)
        {
            const auto x=stimulus(i,seed);input.push_back(x);
            const auto f=e->process(x[0],x[1]);
            check(f.valid==(i>=d),"stream validity");
            for(unsigned ch=0;ch<2;++ch)
            {
                check(std::isfinite(f.gain[ch])&&f.gain[ch]>=0.&&f.gain[ch]<=1.,"bounded gain");
                check(std::isfinite(f.audio[ch])&&std::abs(f.audio[ch])<=e->sampleCeiling(),"sample ceiling");
                check(f.reduction[ch]==1.-f.gain[ch],"reduction telemetry");
                if(i>=d&&ch<c.channels)
                    check(std::abs(static_cast<double>(f.audio[ch])-input[i-d][ch]*f.gain[ch])<=6e-8,"aligned multiplication");
                else check(f.audio[ch]==0.f,"unused or startup channel silence");
            }
            if(c.stereoLink==1.||c.channels==1)check(f.gain[0]==f.gain[1],"linked or mono gain equality");
        }
        e->reset();
        for(unsigned i=0;i<d;++i)check(!e->process(0.,0.).valid,"reset startup");
        check(e->process(0.,0.).valid,"reset latency");
    }
    LimiterEngine::Config c;
    c.lookahead=0;c.stereoLink=0.;
    check(e->prepare(c),"independent test prepare");
    const auto d=e->latencySamples();
    for(unsigned i=0;i<d+32;++i)
    {
        const auto f=e->process(i==0?2.f:0.f,.125f);
        if(i>=d)check(f.audio[1]==.125f&&f.gain[1]==1.,"independent channel isolation");
        if(i==d)check(f.audio[0]>0.f&&f.audio[0]<=e->sampleCeiling()&&f.gain[0]<1.,"impulse attenuation alignment");
    }
    auto bad=c;bad.lookahead=4097;
    check(!e->prepare(bad)&&e->latencySamples()==d,"invalid prepare preserves config");
    bad=c;bad.sampleRate=std::numeric_limits<double>::quiet_NaN();
    check(!e->prepare(bad),"invalid sample rate");
    e->reset();
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    for(unsigned i=0;i<d+16;++i)
    {
        const auto f=e->process(i==0?nan:0.f,i==0?inf:0.f);
        check(f.audio[0]==0.f&&f.audio[1]==0.f,"invalid audio sanitised");
    }
    e->reset();
    for(unsigned i=0;i<d+64;++i)
    {
        const auto f=e->process(std::numeric_limits<float>::max(),-std::numeric_limits<float>::max());
        check(std::isfinite(f.audio[0])&&std::abs(f.audio[0])<=e->sampleCeiling(),"extreme float finite");
    }
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
