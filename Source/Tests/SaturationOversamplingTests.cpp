#include "../DSP/Saturation/SaturationOversampling.h"
#include <limits>

namespace
{
    // Frozen high-rate ring implementation from pre-optimization commit 20a1d9a.
    // Independent indexing/layout, identical coefficients and accumulation order.
    class LegacyOversampler
    {
        struct Ring
        {
            std::array<double,256> values {};
            unsigned head=0;
            void push(double x) noexcept
            { head=(head+1u)&255u;values[head]=std::abs(x)<1e-30?0.:x; }
            double at(unsigned lag)const noexcept {return values[(head-lag)&255u];}
            double odd()const noexcept
            {
                double sum=0;
                for(unsigned i=0;i<32;++i)
                {
                    const unsigned k=2*i+1;
                    sum+=synthcat::dsp::saturationHalfband[i]*(at(k)+at(128-k));
                }
                return sum;
            }
        };
        struct Stage {Ring up,down;};
        std::array<Stage,3> state {};
        unsigned stages;
        double run(unsigned depth,double x,synthcat::dsp::SaturationModel model) noexcept
        {
            if(depth==stages)return synthcat::dsp::saturate(x,model);
            auto& s=state[depth];
            s.up.push(x);
            const double even=run(depth+1,s.up.at(64),model);
            s.up.push(0);
            const double odd=run(depth+1,2*s.up.odd(),model);
            s.down.push(even);
            const double y=.5*s.down.at(64)+s.down.odd();
            s.down.push(odd);
            return std::abs(y)<1e-30?0.:y;
        }
    public:
        explicit LegacyOversampler(unsigned n):stages(n){}
        void reset()noexcept{state={};}
        double process(double x,synthcat::dsp::SaturationModel m)noexcept
        {
            x=std::isfinite(x)&&std::abs(x)>=1e-30?std::clamp(x,-32.,32.):0.;
            return run(0,x,m);
        }
    };

    template<class Check>
    void runOversamplingChecks (Check check)
    {
        using namespace synthcat::dsp;
        constexpr double pi = 3.14159265358979323846;
        constexpr std::array<SaturationFactor, 3> factors { SaturationFactor::x2, SaturationFactor::x4, SaturationFactor::x8 };
        constexpr double golden[12][2] = {
            {0.32950351413008028, -0.042939480575642966}, {0.372959372671962, -0.042304789574818875},
            {0.33461408897795725, -0.042242734893989997}, {0.38901039089711598, -0.042333124531561545},
            {0.59699205571218816, 0.59870547931675944}, {0.7770778237404623, 0.78043790741639052},
            {0.59857837634599409, 0.60067357953451017}, {0.83399603464341898, 0.83669442517156345},
            {0.00405326671478194, -0.25199662980273491}, {0.0031349477069122066, -0.23161906503252072},
            {0.0051157427059582237, -0.22062339342715565}, {0.002225810104645478, -0.23566895442921637}
        };
        unsigned row = 0;
        for (auto factor : factors)
        {
            SaturationOversampling os (factor);
            unsigned peak = 0; double maximum = 0, sum = 0;
            for (unsigned i = 0; i < 512; ++i)
            {
                const double y = os.processLinearSample (i == 0 ? 1.0 : 0.0);
                sum += y;
                if (std::abs (y) > maximum) { maximum = std::abs (y); peak = i; }
            }
            check (peak == os.latencySamples() && os.factor() == static_cast<unsigned> (factor), "Integer impulse latency");
            check (std::abs (sum-1) < 1e-12, "Linear round-trip DC unity");
            os.reset();
            double re = 0, im = 0;
            for (unsigned i = 0; i < 512+4410; ++i)
            {
                const double phase = 2*pi*20000*i/44100;
                const double y = os.processLinearSample (std::sin (phase));
                if (i >= 512) { re += y*std::cos (phase); im += y*std::sin (phase); }
            }
            check (std::abs (20*std::log10 (2*std::hypot (re,im)/4410)) < 0.005, "20 kHz round-trip passband at 44.1 kHz");
            for (unsigned m = 0; m < 4; ++m, ++row)
            {
                const auto model = static_cast<SaturationModel> (m);
                os.reset();
                for (unsigned i = 0; i < 384; ++i)
                {
                    const double y = os.processSample (.8*std::sin (.137*i)+.3*std::cos (.391*i), model);
                    if (i == 111 || i == 383)
                        check (std::abs (y-golden[row][i == 111 ? 0 : 1]) < 2e-12, "Independent NumPy convolution reference");
                }
                std::array<float, 513> a {}, b {};
                for (unsigned i = 0; i < a.size(); ++i) a[i] = static_cast<float> (2*std::sin (.2*i));
                b = a; os.reset(); os.processBlock (a.data(), a.size(), model); os.reset();
                for (std::size_t i = 0; i < b.size(); i += 17)
                    os.processBlock (b.data()+i, std::min (std::size_t {17}, b.size()-i), model);
                check (a == b, "Reset and block partition independence");
                os.processBlock (nullptr, 100, model); os.processBlock (b.data(), 0, model);
                os.reset(); bool finite = true;
                for (double x : {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), -1e300, 1e300})
                    finite = finite && std::isfinite (os.processSample (x, model));
                for (unsigned i = 0; i < 512; ++i) finite = finite && std::isfinite (os.processSample (0, model));
                check (finite, "Invalid and extreme input recovery");
                os.reset();
                re = im = 0; double rawRe = 0, rawIm = 0;
                // Folded fifth at 13 kHz (7 kHz input); fifth at 11 kHz and
                // eleventh at 5 kHz (17 kHz input). Target depends on factor.
                const double f = factor == SaturationFactor::x2 ? 7 : 17;
                const double alias = factor == SaturationFactor::x2 ? 13 : factor == SaturationFactor::x4 ? 11 : 5;
                for (unsigned i = 0; i < 512+4032; ++i)
                {
                    const double x = 2*std::sin (2*pi*f*i/48);
                    const double y = os.processSample (x, model), raw = saturate (x, model);
                    if (i >= 512)
                    {
                        const double p = 2*pi*alias*i/48;
                        re += y*std::cos (p); im += y*std::sin (p);
                        rawRe += raw*std::cos (p); rawIm += raw*std::sin (p);
                    }
                }
                check (std::hypot (re,im) < 0.001*std::hypot (rawRe,rawIm), "Selected folded harmonic reduced by >60 dB");
            }
        }
        // Compare every output sample across ring wraps, reset, invalid inputs
        // and time-varying input. Tolerance accommodates compiler FMA choices.
        for(auto factor:factors)
            for(unsigned m=0;m<4;++m)
            {
                SaturationOversampling optimized(factor);
                LegacyOversampler legacy(factor==SaturationFactor::x8?3u:factor==SaturationFactor::x4?2u:1u);
                bool same=true;
                for(unsigned i=0;i<8192;++i)
                {
                    if(i==4097){optimized.reset();legacy.reset();}
                    double x=2*std::sin(.017*i)+.1*std::cos(.913*i);
                    if(i%997==0)x=std::numeric_limits<double>::quiet_NaN();
                    else if(i%971==0)x=1e300;
                    else if(i%953==0)x=1e-35;
                    const auto model=static_cast<SaturationModel>(m);
                    const auto a=optimized.processSample(x,model),b=legacy.process(x,model);
                    same=same&&std::isfinite(a)&&std::abs(a-b)<2e-12;
                }
                check(same,"Optimized polyphase rings match legacy sample stream");
            }
        SaturationOversampling left (SaturationFactor::x8), right (SaturationFactor::x8);
        bool isolated = true;
        for (unsigned i = 0; i < 512; ++i)
        {
            (void) left.processSample (i == 0 ? 1.0 : 0.0, SaturationModel::Tube);
            isolated = isolated && right.processSample (0, SaturationModel::Tube) == 0;
        }
        check (isolated, "Independent channel state");
    }
}

#ifdef SYNTHCAT_OVERSAMPLING_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runOversamplingChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
#include "AllocationTracker.h"
class SaturationOversamplingTests final : public synthcat::test::SynthCatTest
{
public:
    SaturationOversamplingTests() : SynthCatTest ("Phase 5: saturation oversampling") {}
    void runTest() override
    {
        begin ("Latency, response, independent reference, aliasing and stream invariants");
        runOversamplingChecks ([this](bool ok, const char* message) { expect (ok, message); });
        begin ("Allocation tracking");
        if (!synthcat::test::trackingAvailable()) { skip ("Allocation tracker unavailable"); return; }
        using namespace synthcat::dsp;
        for (auto factor : { SaturationFactor::x2, SaturationFactor::x4, SaturationFactor::x8 })
        {
            SaturationOversampling os (factor);
            std::array<float, 512> samples {}; samples.fill (0.7f);
            synthcat::test::ScopedAllocationCounter counter;
            os.processBlock (samples.data(), samples.size(), SaturationModel::Tube);
            const auto allocations = counter.finish();
            expect (allocations == 0, "No tracked allocations in oversampling");
        }
    }
};
static SaturationOversamplingTests saturationOversamplingTests;
#endif
