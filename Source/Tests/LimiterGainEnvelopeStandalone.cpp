#include "../DSP/Limiter/LimiterGainEnvelope.h"
#include "../DSP/Limiter/LookaheadGainScheduler.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>

using synthcat::dsp::LimiterGainEnvelope;
using synthcat::dsp::LookaheadGainScheduler;
static unsigned checks=0,failures=0;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;if(failures<=20)std::cerr<<name<<'\n';}
}
constexpr std::array<double,6> rates{44100,48000,88200,96000,176400,192000};
constexpr std::array<double,3> releases{5,100,2000};
constexpr std::array<double,3> links{0,.5,1};
constexpr unsigned count=4096;

static std::array<double,2> caps(unsigned i,std::uint32_t& s)
{
    s=s*1664525u+1013904223u;
    const double l=i%23==0?static_cast<double>(s>>16)/65535.:1.;
    s=s*1664525u+1013904223u;
    const double r=i%31==0?static_cast<double>(s>>16)/65535.:1.;
    return {i%997==0?0.:l,i%719==0?0.:r};
}
int main(int argc,char** argv)
{
    LimiterGainEnvelope e;
    if(argc==2&&std::string(argv[1])=="--dump")
    {
        std::cout<<std::setprecision(17);
        for(double rate:rates)for(double ms:releases)for(double link:links)
        {
            if(!e.prepare(rate,ms,link))return 2;
            std::uint32_t seed=0x9e3779b9u;
            for(unsigned i=0;i<count;++i)
            {
                const auto c=caps(i,seed);const auto f=e.process(c[0],c[1]);
                std::cout<<rate<<','<<ms<<','<<link<<','<<f.gain[0]<<','<<f.gain[1]<<'\n';
            }
        }
        return 0;
    }
    check(e.process(1.,1.).gain[0]==0.,"unprepared fail closed");
    for(double rate:rates)for(double ms:releases)for(double link:links)
    {
        check(e.prepare(rate,ms,link),"valid preparation");
        check(e.process(1.,1.).gain==std::array<double,2>{1.,1.},"exact unity");
        const auto first=e.process(.25,1.);
        check(first.gain[0]==.25&&first.gain[1]==1.-.75*link,"isolated attack and link endpoints");
        const unsigned steps=static_cast<unsigned>(std::llround(rate*ms/1000.));
        LimiterGainEnvelope::Frame f;
        for(unsigned i=0;i<steps;++i)f=e.process(1.,1.);
        const double expected=1.-.75*std::exp(-1000.*steps/(rate*ms));
        check(std::abs(f.gain[0]-expected)<2e-10,"analytical release time constant");
        check(std::abs(f.gain[1]-(1.+link*(expected-1.)))<2e-10,"linked release");
        e.reset();
        std::uint32_t seed=0x9e3779b9u;
        for(unsigned i=0;i<count;++i)
        {
            const auto c=caps(i,seed);const auto v=e.process(c[0],c[1]);
            for(unsigned ch=0;ch<2;++ch)
            {
                check(std::isfinite(v.gain[ch])&&v.gain[ch]>=0.&&v.gain[ch]<=c[ch],"per-channel cap constraint");
                check(v.reduction[ch]==1.-v.gain[ch],"linear reduction telemetry");
            }
            if(link==1.)check(v.gain[0]==v.gain[1],"full link exact equality");
        }
        e.reset();
        check(e.process(1.,1.).gain==std::array<double,2>{1.,1.},"reset exact unity");
    }
    check(e.prepare(48000,100,0),"valid reset");
    e.process(.25,.5);
    const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
    check(!e.prepare(nan,100,0)&&!e.prepare(48000,0,0)&&!e.prepare(48000,100,inf)
          &&!e.prepare(48000,100,1.1)&&!e.prepare(192001,100,0),"invalid configuration rejected");
    check(e.process(.25,.5).gain==std::array<double,2>{.25,.5},"invalid prepare preserves state");
    check(e.process(nan,inf).gain==std::array<double,2>{0.,0.},"nonfinite caps fail closed");
    e.reset();
    check(e.process(-1.,2.).gain==std::array<double,2>{0.,1.},"out-of-range caps clamped");

    // Independent time-varying recurrence; interruption and unchanged
    // target requests do not reset state or extend an in-progress ramp.
    for(double rate:rates)
    {
        check(e.prepare(rate,150,1),"dynamic prepare");
        const auto n=static_cast<unsigned>(std::llround(rate*.02));
        const double a0=-std::expm1(-1000./(rate*150.));
        const double a1=-std::expm1(-1000./(rate*5.));
        const double a2=-std::expm1(-1000./(rate*2000.));
        std::array<double,2> own{1.,1.};
        double aStart=a0,aEnd=a1,lStart=1.,lEnd=0.;
        double alpha=a0,link=1.;
        unsigned start=0;
        std::uint32_t seed=37;
        for(unsigned i=0;i<3*n;++i)
        {
            if(i==0)check(e.setRecovery(5,0),"first request");
            if(i==n/2)
            {
                aStart=alpha;lStart=link;aEnd=a2;lEnd=.7;start=i;
                check(e.setRecovery(2000,.7),"interrupted ramp");
            }
            if(i>n/2&&i%29==0)check(e.setRecovery(2000,.7),"repeated target");
            if(i==n)check(!e.setRecovery(nan,.1)&&!e.setRecovery(150,inf),"invalid live targets");
            const auto f=std::min(1.,static_cast<double>(i-start+1)/n);
            alpha=aStart+(aEnd-aStart)*f;link=lStart+(lEnd-lStart)*f;
            const auto cap=caps(i,seed);
            const auto actual=e.process(cap[0],cap[1]);
            for(unsigned ch=0;ch<2;++ch)
                own[ch]=cap[ch]<=own[ch]?cap[ch]:own[ch]+alpha*(cap[ch]-own[ch]);
            for(unsigned ch=0;ch<2;++ch)
            {
                const double expected=(1.-link)*own[ch]+link*std::min(own[0],own[1]);
                check(std::abs(actual.gain[ch]-expected)<2e-10,"independent dynamic envelope reference");
                check(actual.gain[ch]>=0.&&actual.gain[ch]<=cap[ch],"dynamic cap bound");
            }
        }
        e.reset();
        const auto f=e.process(.25,1.);
        check(std::abs(f.gain[1]-.475)<2e-12,"reset adopts current target");
    }

    // Compose two already-tested lookahead schedulers with the new stage.
    // The final gains must respect the original delayed scalar caps.
    auto l=std::make_unique<LookaheadGainScheduler>();
    auto r=std::make_unique<LookaheadGainScheduler>();
    constexpr unsigned look=240;
    std::array<std::array<double,2>,look+1> history{};
    for(double link:links)
    {
        check(l->prepare(look)&&r->prepare(look)&&e.prepare(48000,100,link),"composition prepare");
        std::uint32_t seed=17;
        for(unsigned i=0;i<50000;++i)
        {
            const auto c=caps(i,seed);history[i%(look+1)]=c;
            const auto a=l->process(c[0]),b=r->process(c[1]);
            check(a.valid==b.valid,"aligned lookahead validity");
            if(a.valid)
            {
                const auto f=e.process(a.gain,b.gain);
                const auto original=history[(i-look)%(look+1)];
                check(f.gain[0]<=original[0]&&f.gain[1]<=original[1],"composed delayed cap constraint");
                if(link==1.)check(f.gain[0]==f.gain[1],"composed full link");
            }
        }
    }
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
