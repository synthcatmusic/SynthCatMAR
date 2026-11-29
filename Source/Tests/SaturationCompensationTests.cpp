#include "../DSP/Saturation/SaturationCompensation.h"
#include "../DSP/Saturation/SaturationReferenceTable.h"
#include <limits>

namespace
{
    template<class Check>
    void runCompensationChecks (Check check)
    {
        using namespace synthcat::dsp;
        for (double rate : {44100.,48000.,88200.,96000.,176400.,192000.})
        {
            SaturationDcBlocker dc; dc.prepare (rate);
            const double k = std::tan (saturationPi*2/rate), a = (1-k)/(1+k), b = 1/(1+k);
            check (std::abs (dc.process (1)-b)<1e-14, "Impulse first sample");
            bool impulse = true;
            for (int i=1;i<128;++i)
                impulse = impulse && std::abs (dc.process (0)-b*(a-1)*std::pow (a,i-1))<2e-14;
            check (impulse, "Analytic impulse tail");
            dc.reset(); double y=0;
            for (unsigned i=0;i<static_cast<unsigned> (2*rate);++i) y=dc.process (.5);
            check (std::abs (y)<1e-10, "DC step settles in two seconds");
            for (double f : {2.,20.,1000.})
            {
                dc.reset(); double re=0, im=0;
                const auto n=static_cast<unsigned> (rate);
                for (unsigned i=0;i<3*n;++i)
                {
                    const double p=2*saturationPi*f*i/rate;
                    y=dc.process (std::sin (p));
                    if (i>=2*n) {re+=y*std::cos (p); im+=y*std::sin (p);}
                }
                const double w=std::tan (saturationPi*f/rate);
                const double expected=w/std::hypot (w,k);
                check (std::abs (2*std::hypot (re,im)/n-expected)<1e-9, "Bilinear high-pass response");
            }
            SaturationGainCompensation g; g.prepare (rate);
            const unsigned n=g.rampSamples();
            check (n==static_cast<unsigned> (std::ceil (.05*rate)) && g.advance()==1, "50 ms and default unity");
            g.setTarget (true,2); bool ramp=true;
            for (unsigned i=1;i<=n;++i)
            {
                if (i%37==0) g.setTarget (true,2);
                ramp=ramp && std::abs (g.advance()-(1+static_cast<double> (i)/n))<1e-11;
            }
            check (ramp && g.advance()==2, "Linear ramp, unchanged targets, exact endpoint");
            g.setTarget (false,2); const double first=g.advance();
            check (std::abs (first-(2-1./n))<1e-14, "Disable ramps to unity");
            g.setTarget (true,3);
            check (std::abs (g.advance()-(first+(3-first)/n))<1e-14, "Retarget continuity");
        }
        const double nan=std::numeric_limits<double>::quiet_NaN(), inf=std::numeric_limits<double>::infinity();
        SaturationDcBlocker l,r; l.prepare (nan); r.prepare (48000);
        bool isolated=true, finite=true;
        for (double x : {nan,inf,-inf,1e300,-1e300,0.0})
        {
            finite=finite && std::isfinite (l.process (x));
            isolated=isolated && r.process (0)==0;
        }
        check (finite && isolated, "Invalid samples and independent channel state");
        l.reset(); check (l.process (0)==0, "Reset clears state");
        check (std::abs (referenceCompensation ([](double x){return x;})-1)<1e-14, "Unity reference");
        check (std::abs (referenceCompensation ([](double x){return .5*x+.2;})-2)<1e-14, "AC RMS excludes DC");
        check (referenceCompensation ([](double x){return .01*x;})==maxCompensationGain, "Boost limit");
        check (referenceCompensation ([](double x){return 10*x;})==minCompensationGain, "Cut limit");
        check (referenceCompensation ([](double){return .25;})==1, "DC-only reference returns unity");
        check (referenceCompensation ([nan](double){return nan;})==1, "Invalid reference returns unity");
        constexpr double golden=1.036587321157787;
        const auto tube=[](double x){const double t=std::tanh(x); return t/(1+.35*t);};
        check (std::abs (referenceCompensation (tube)-golden)<2e-12, "Independent Tube AC RMS reference");
        SaturationGainCompensation g; g.prepare (nan); g.setTarget (true,inf);
        check (g.rampSamples()==2400 && g.advance()==1, "Invalid gain and clock fallback");
        const auto& table=saturationReferenceTable();
        for(auto model:{SaturationModel::Tube,SaturationModel::Tape,SaturationModel::Transformer,SaturationModel::Clean})
            for(double drive:{0.,.05,3.55,9.95,15.05,21.35,24.})
                for(double character:{-1.,-.43,0.,.37,1.})
                    for(double intensity:{0.,.27,.83,1.})
                    {
                        SaturationTargets t{drive,.42,character,intensity,-6};
                        SaturationControls controls;controls.prepare(48000,t);
                        const auto f=controls.advance();
                        const double exact=referenceCompensation([&](double x){return controlledWet(x,model,f);});
                        const double approx=table.gain(t,model);
                        check(std::abs(20*std::log10(approx/exact))<.005,"Reference table interpolation versus direct AC RMS");
                    }
        check(table.gain({nan,0,nan,nan,0},SaturationModel::Tube)>0,"Invalid reference targets sanitized");
    }
}
#ifdef SYNTHCAT_COMPENSATION_STANDALONE
#include <iostream>
int main()
{
    int checks=0, failures=0;
    runCompensationChecks ([&](bool ok,const char* msg){++checks;if(!ok){++failures;std::cerr<<msg<<'\n';}});
    std::cout<<checks<<" checks, "<<failures<<" failures\n"; return failures!=0;
}
#else
#include "SynthCatTest.h"
#include "AllocationTracker.h"
class SaturationCompensationTests final : public synthcat::test::SynthCatTest
{
public:
    SaturationCompensationTests() : SynthCatTest ("Phase 5: saturation DC and compensation") {}
    void runTest() override
    {
        begin ("DC response, calibration and ramps");
        runCompensationChecks ([this](bool ok,const char* msg){expect(ok,msg);});
        begin ("Allocation tracking");
        if (!synthcat::test::trackingAvailable()) { skip ("Allocation tracker unavailable"); return; }
        using namespace synthcat::dsp;
        SaturationDcBlocker dc; dc.prepare (48000);
        SaturationGainCompensation g; g.prepare (48000);
        synthcat::test::ScopedAllocationCounter counter;
        g.setTarget (true,2); double y=0;
        for (int i=0;i<4096;++i) y+=g.advance()*dc.process (.5);
        const auto allocations=counter.finish();
        expect (allocations==0 && std::isfinite(y), "No tracked allocations in streaming kernels");
    }
};
static SaturationCompensationTests saturationCompensationTests;
#endif
