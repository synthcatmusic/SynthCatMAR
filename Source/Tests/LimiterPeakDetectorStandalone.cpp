#include "../DSP/TruePeakMeter/LimiterPeakDetector.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using synthcat::dsp::LimiterPeakDetector;
constexpr double pi=3.1415926535897932384626433832795;
constexpr unsigned n=960;
static unsigned checks=0,failures=0;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;std::cerr<<name<<'\n';}
}
static std::vector<float> signal(unsigned count)
{
    std::vector<float> x(count);std::uint32_t s=0x9e3779b9u;
    for(auto& v:x){s=s*1664525u+1013904223u;v=static_cast<float>(static_cast<int>(s>>16)-32768)/32768.f;}
    return x;
}
int main(int argc,char** argv)
{
    LimiterPeakDetector d;d.prepare();
    if(argc==2&&std::string(argv[1])=="--dump")
    {
        std::cout<<std::setprecision(17);
        auto x=signal(2048);x.resize(x.size()+d.flushSamples,0.f);
        for(float v:x){const auto f=d.process(v);for(unsigned p=0;p<8;++p)std::cout<<f.phases[p]<<(p==7?'\n':',');}
        return 0;
    }
    const auto x=signal(4096);
    for(unsigned i=0;i<x.size();++i)
    {
        const auto f=d.process(x[i]);
        const float expected=i<d.delaySamples?0.f:x[i-d.delaySamples];
        check(f.phases[0]==expected&&f.delayedSample==std::abs(expected),"exact integer phase alignment");
        check(std::isfinite(f.truePeak)&&f.truePeak>=f.delayedSample,"finite and sample lower bound");
    }
    d.reset();
    for(unsigned i=0;i<d.flushSamples+8;++i)
    {
        const auto f=d.process(.5f);
        if(i>=d.flushSamples)for(double p:f.phases)check(std::abs(p-.5)<2e-13,"DC unity");
    }
    d.reset();
    auto invalid=d.process(std::numeric_limits<float>::quiet_NaN());
    check(invalid.truePeak==0.,"NaN sanitization");
    invalid=d.process(std::numeric_limits<float>::infinity());
    check(invalid.truePeak==0.,"Inf sanitization");
    for(unsigned i=0;i<1000;++i)
        check(std::isfinite(d.process(i%2?std::numeric_limits<float>::max():-std::numeric_limits<float>::max()).truePeak),"finite extreme float");
    for(unsigned i=0;i<d.flushSamples;++i)d.process(0.);
    check(d.process(0.).truePeak==0.,"finite FIR tail flush");
    // All banks reach exactly 1 at the selected fractional position.  The
    // fixed normalized filter is the same at each supported base sample rate.
    const std::array<std::array<unsigned,2>,7> bands{{{100,122},{240,241},{345,367},{430,452},{455,477},{471,479},{1,479}}};
    double worst=0.,highest=0.;
    for(auto band:bands)
        for(unsigned phase=0;phase<=16;++phase)
        {
            const double offset=phase/32.;
            std::array<float,n> period{};
            for(unsigned i=0;i<n;++i)
            {
                double sum=0.;
                for(unsigned bin=band[0];bin<band[1];++bin)
                    sum+=std::cos(2*pi*bin*(i-offset)/n);
                period[i]=static_cast<float>(sum/(band[1]-band[0]));
            }
            d.reset();double peak=0.;
            for(unsigned rep=0;rep<2;++rep)
                for(float s:period)
                {
                    const auto f=d.process(s);
                    if(rep==1)peak=std::max(peak,f.truePeak);
                }
            const double db=20*std::log10(peak);
            worst=std::min(worst,db);highest=std::max(highest,db);
            check(db>=-.07&&db<=.03,"selected periodic bank accuracy");
        }
    std::cout<<std::setprecision(10)<<"Selected bank min/max error: "<<worst<<" / "<<highest<<" dB\n";
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
