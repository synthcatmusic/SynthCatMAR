#include "../DSP/Saturation/SaturationControls.h"
#include <limits>

namespace
{
    template<class Check>
    void runControlsChecks (Check check)
    {
        using namespace synthcat::dsp;
        for (double rate : {44100.,48000.,88200.,96000.,176400.,192000.,1536000.})
        {
            SaturationControls c; c.prepare (rate);
            const auto n = c.rampSamples();
            check (n == static_cast<unsigned> (std::ceil (.02*rate)), "20 ms sample count");
            SaturationTargets t {20.,0.,1.,0.,-20.}; c.setTargets (t);
            bool linear = true;
            for (unsigned i = 1; i <= n; ++i)
            {
                if (i % 31 == 0) c.setTargets (t); // unchanged snapshots must not restart ramps
                const auto p = c.advance(); const double a = static_cast<double> (i)/n;
                linear = linear && std::abs (p.drive-(1+9*a)) < 1e-10
                    && std::abs (p.mix-(1-a)) < 1e-10 && std::abs (p.character-a) < 1e-10
                    && std::abs (p.intensity-(1-a)) < 1e-10 && std::abs (p.output-(1-.9*a)) < 1e-10;
            }
            check (linear, "Linear gain-domain reference; no retrigger on same target");
            const auto p = c.advance();
            check (p.drive == 10 && p.mix == 0 && p.character == 1 && p.intensity == 0 && std::abs (p.output-.1)<1e-15, "Exact terminal target");
            c.setTargets ({}); const auto q = c.advance();
            check (std::abs (q.drive-(10-9./n)) < 1e-12, "Retarget starts from current value");
            c.setTargets (t); const auto r = c.advance();
            check (std::abs (r.drive-(q.drive+(10-q.drive)/n)) < 1e-12, "Mid-ramp retarget continuous");
        }
        SaturationControls c; c.prepare (0, {99,-5,9,-2,-99}); auto p = c.advance();
        check (c.rampSamples()==960 && std::abs (p.drive-std::pow(10.,1.2))<1e-14 && p.mix==0 && p.character==1 && p.intensity==0 && std::abs(p.output-std::pow(10.,-1.2))<1e-14, "Clamps and invalid clock fallback");
        const double nan=std::numeric_limits<double>::quiet_NaN(), inf=std::numeric_limits<double>::infinity();
        c.prepare (48000, {nan,inf,nan,-inf,nan}); p=c.advance();
        check (p.drive==1 && p.mix==1 && p.character==0 && p.intensity==1 && p.output==1, "Nonfinite target defaults");
        constexpr std::array<double,4> golden {0.4565111875687094,0.47283938657365765,0.45991618426194408,0.45740427539667883};
        for (unsigned m=0;m<4;++m)
        {
            auto model=static_cast<SaturationModel>(m);
            p={}; check (std::abs(controlledWet(.7,model,p)-saturate(.7,model))<1e-15, "Default matches core");
            p.drive=10; p.intensity=0; check(controlledWet(.7,model,p)==.7, "Zero intensity transparent");
            p.intensity=1; p.character=1;
            check(std::abs(controlledWet(.7,model,p)-saturate(7,static_cast<SaturationModel>((m+1)%4))/10)<1e-15,"Positive character endpoint");
            p.character=-1;
            check(std::abs(controlledWet(.7,model,p)-saturate(7,static_cast<SaturationModel>((m+3)%4))/10)<1e-15,"Negative character endpoint");
            p.character=.25; p.intensity=.4;
            const double expected=.6*.7+.4*(.75*saturate(7,model)+.25*saturate(7,static_cast<SaturationModel>((m+1)%4)))/10;
            check(std::abs(controlledWet(.7,model,p)-expected)<1e-15,"Independent weighted-sum formula");
            check(std::abs(controlledWet(.7,model,p)-golden[m])<2e-12,"Independent Python curve reference");
            check(controlledWet(nan,model,p)==0 && controlledWet(inf,model,p)==0,"Nonfinite input silent");
        }
        p={}; p.mix=.25; p.output=2;
        check(controlledMix(.5,.25,p)==.875,"Linear aligned mix and output");
        p.mix=0; check(controlledMix(.5,nan,p)==1,"Dry with output gain");
        p.mix=1; check(controlledMix(inf,.5,p)==1,"Wet with output gain");
    }
}
#ifdef SYNTHCAT_CONTROLS_STANDALONE
#include <iostream>
int main()
{
    int checks=0, failures=0;
    runControlsChecks([&](bool ok,const char* msg){++checks;if(!ok){++failures;std::cerr<<msg<<'\n';}});
    std::cout<<checks<<" checks, "<<failures<<" failures\n"; return failures!=0;
}
#else
#include "SynthCatTest.h"
#include "AllocationTracker.h"
class SaturationControlsTests final : public synthcat::test::SynthCatTest
{
public:
    SaturationControlsTests() : SynthCatTest("Phase 5: saturation controls") {}
    void runTest() override
    {
        begin("Ramps, retargeting and control semantics");
        runControlsChecks([this](bool ok,const char* msg){expect(ok,msg);});
        begin("Allocation tracking");
        if (!synthcat::test::trackingAvailable()) { skip("Allocation tracker unavailable"); return; }
        using namespace synthcat::dsp;
        SaturationControls c; c.prepare(48000);
        double y=0;
        synthcat::test::ScopedAllocationCounter counter;
        c.setTargets({12,.5,.5,.5,-6});
        for (int i=0;i<2048;++i) {const auto p=c.advance();y+=controlledMix(.5,controlledWet(.5,SaturationModel::Tube,p),p);}
        const auto allocations=counter.finish();
        expect(allocations==0 && std::isfinite(y),"No tracked allocations in controls");
    }
};
static SaturationControlsTests saturationControlsTests;
#endif
