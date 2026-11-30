#include "../DSP/Limiter/LookaheadGainScheduler.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using synthcat::dsp::LookaheadGainScheduler;
static unsigned checks=0,failures=0;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;if(failures<=20)std::cerr<<name<<'\n';}
}
static std::vector<double> caps(unsigned count)
{
    std::vector<double> x(count,1.);
    std::uint32_t s=0x9e3779b9u;
    for(unsigned i=0;i<count;++i)
    {
        s=s*1664525u+1013904223u;
        if(i%11==0)x[i]=static_cast<double>(s>>16)/65535.;
        if(i%997==0)x[i]=0.;
    }
    return x;
}
int main(int argc,char** argv)
{
    auto d=std::make_unique<LookaheadGainScheduler>();
    constexpr unsigned count=12000;
    const auto x=caps(count);
    const unsigned lengths[]={0,1,7,64,240,1024,4096};
    if(argc==2&&std::string(argv[1])=="--dump")
    {
        std::cout<<std::setprecision(17);
        for(unsigned l:lengths)
        {
            if(!d->prepare(l))return 2;
            for(double c:x){const auto f=d->process(c);std::cout<<l<<','<<f.gain<<','<<f.valid<<'\n';}
        }
        return 0;
    }
    for(unsigned l:lengths)
    {
        check(d->prepare(l),"prepare supported");
        check(d->lookaheadSamples()==l,"declared latency");
        for(unsigned i=0;i<count;++i)
        {
            const auto f=d->process(x[i]);
            check(f.valid==(i>=l),"valid after exact lookahead");
            check(std::isfinite(f.gain)&&f.gain>=0.&&f.gain<=1.,"bounded finite gain");
            if(f.valid)check(f.gain<=x[i-l],"gain never exceeds delayed cap");
        }
        d->reset();
        for(unsigned i=0;i<2*l+20;++i)
        {
            const auto f=d->process(1.);
            check(f.gain==1.,"unity exact after reset");
        }
        // Isolated step at time 2L+2. The attack starts on reception;
        // it reaches the required gain at the matching delayed sample.
        d->reset();
        for(unsigned i=0;i<2*l+2;++i)d->process(1.);
        for(unsigned k=0;k<=l;++k)
        {
            const auto f=d->process(k==0?.25:1.);
            const double expected=1.-.75*(k+1)/(l+1);
            check(std::abs(f.gain-expected)<2e-13,"linear lookahead attack");
        }
        for(unsigned k=0;k<=l;++k)
        {
            const auto f=d->process(1.);
            const double expected=.25+.75*(k+1)/(l+1);
            check(std::abs(f.gain-expected)<2e-13,"linear lookahead recovery");
        }
    }
    check(!d->prepare(4097),"reject unsupported length");
    check(d->lookaheadSamples()==4096,"invalid prepare preserves state");
    d->prepare(0);
    check(d->process(std::numeric_limits<double>::quiet_NaN()).gain==0.,"NaN cap fail closed");
    check(d->process(std::numeric_limits<double>::infinity()).gain==0.,"Inf cap fail closed");
    check(d->process(-1.).gain==0.,"negative cap");
    check(d->process(2.).gain==1.,"cap above unity");
    // Long deterministic stress, no allocation in process/reset source.
    d->prepare(240);
    std::uint32_t s=17;
    std::vector<double> ring(241,1.);
    bool ok=true;
    for(unsigned i=0;i<1000000;++i)
    {
        s=s*1664525u+1013904223u;
        const double cap=static_cast<double>(s>>8)/16777215.;
        ring[i%241]=cap;
        const auto f=d->process(cap);
        ok=ok&&std::isfinite(f.gain)&&f.gain>=0.&&f.gain<=ring[(i+1)%241];
    }
    check(ok,"million sample stress");
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
