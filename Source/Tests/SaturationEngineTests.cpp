#include "../DSP/Saturation/SaturationEngine.h"
#include <limits>

namespace
{
    template<class Check>
    void runEngineChecks (Check check)
    {
        using namespace synthcat::dsp;
        constexpr unsigned n=4096;
        for (auto factor : {SaturationFactor::x2,SaturationFactor::x4,SaturationFactor::x8})
        {
            SaturationEngine e;
            std::array<float,n> a {},b {},input {};
            for (unsigned i=0;i<n;++i) input[i]=static_cast<float>(.7*std::sin(.13*i));
            a=input; float* ptr[]={a.data(),b.data()};
            e.prepare(48000,factor); e.process(ptr,2,n);
            bool exact=true, silent=true;
            for(unsigned i=0;i<n;++i)
            {
                exact=exact && a[i]==(i<e.latency?0:input[i-e.latency]);
                silent=silent && b[i]==0;
            }
            check(exact,"Default bypass bit exact at fixed 112 samples");
            check(silent,"No cross-channel leakage");
            a=input; b=input; e.prepare(48000,factor,{},SaturationModel::Tube,true); e.process(ptr,2,n);
            check(a==b,"Identical stereo channels share control timing");
            check(a[2048]!=input[2048-e.latency],"Active engine changes audio");
            std::array<float,n> whole=a;
            a=input; e.prepare(48000,factor,{},SaturationModel::Tube,true);
            for(unsigned i=0;i<n;i+=31){float* q[]={a.data()+i};e.process(q,1,std::min(31u,n-i));}
            check(a==whole,"Mono/stereo and partition independent");
            a=input; e.prepare(48000,factor,{0,0,0,1,0},SaturationModel::Tube,true);e.process(ptr,1,n);
            exact=true; for(unsigned i=0;i<n;++i) exact=exact&&a[i]==(i<e.latency?0:input[i-e.latency]);
            check(exact,"Mix zero, output unity is aligned dry");
            a=input; e.prepare(48000,factor,{},SaturationModel::Tube,true);e.process(ptr,1,1024);
            e.setTargets({12,.7,.25,.8,-3},SaturationModel::Clean,true,true,2);
            float* q[]={a.data()+1024}; e.process(q,1,n-1024);
            bool finite=true; for(float v:a)finite=finite&&std::isfinite(v);
            check(finite,"Simultaneous model and control retarget finite");
            whole=a; a=input;e.prepare(48000,factor,{},SaturationModel::Tube,true);e.process(ptr,1,1024);
            for(unsigned i=1024;i<n;i+=37){e.setTargets({12,.7,.25,.8,-3},SaturationModel::Clean,true,true,2);float* t[]={a.data()+i};e.process(t,1,std::min(37u,n-i));}
            check(a==whole,"Repeated snapshots and retarget partition independent");
            a=input;e.prepare(48000,factor,{},SaturationModel::Tube,true);e.process(ptr,1,1024);e.setTargets({},SaturationModel::Tube,false);e.process(q,1,n-1024);
            exact=true;for(unsigned i=2048;i<n;++i)exact=exact&&a[i]==input[i-e.latency];check(exact,"Enable fade settles to exact aligned bypass");
            e.prepare(48000,factor,{},SaturationModel::Tube,true);a.fill(0);a[0]=std::numeric_limits<float>::quiet_NaN();a[1]=std::numeric_limits<float>::infinity();e.process(ptr,1,n);
            finite=true;for(float v:a)finite=finite&&std::isfinite(v);check(finite,"Invalid samples recover");
        }
        // A restored Auto Gain preset starts at its calibrated coefficient.
        // Test the entire output, including the first delayed samples.
        for (auto factor : {SaturationFactor::x2,SaturationFactor::x4,SaturationFactor::x8})
        {
            SaturationEngine e;
            std::array<float,2048> input {}, dryGain {}, autoGain {};
            for(unsigned i=0;i<input.size();++i)
                input[i]=static_cast<float>(.5*std::sin(.13*i));
            dryGain=input; autoGain=input;
            const SaturationTargets t {12,1,0,1,0};
            e.prepare(48000,factor,t,SaturationModel::Tube,true);
            float* a[]={dryGain.data()}; e.process(a,1,static_cast<unsigned>(dryGain.size()));
            e.prepare(48000,factor,t,SaturationModel::Tube,true,true,2.);
            e.setTargets(t,SaturationModel::Tube,true,true,2.);
            float* b[]={autoGain.data()}; e.process(b,1,static_cast<unsigned>(autoGain.size()));
            bool exact=true;
            for(unsigned i=0;i<input.size();++i)
                exact=exact&&autoGain[i]==2.f*dryGain[i];
            check(exact,"Prepared Auto Gain applies from the first output sample");
        }
        // Live factor changes: same request schedule across block partitions,
        // fixed dry alignment, stereo identity and eventual convergence.
        for (auto from : {SaturationFactor::x2,SaturationFactor::x4,SaturationFactor::x8})
            for (auto to : {SaturationFactor::x2,SaturationFactor::x4,SaturationFactor::x8})
            {
                if (from == to) continue;
                constexpr unsigned length = 8192, change = 1024;
                SaturationEngine e;
                std::array<float,length> x {}, a {}, b {}, stereo {};
                for(unsigned i=0;i<length;++i) x[i]=static_cast<float>(.4*std::sin(.037*i));
                a=x; stereo=x;
                e.prepare(48000,from,{},SaturationModel::Tube,true);
                float* p[]={a.data(),stereo.data()};
                e.process(p,2,change);
                e.requestFactor(to);
                float* q[]={a.data()+change,stereo.data()+change};
                e.process(q,2,length-change);
                check(e.activeFactor()==static_cast<unsigned>(to) && !e.factorTransitioning(),"Live factor settles");
                check(a==stereo,"Live factor stereo symmetry");
                b=x; e.prepare(48000,from,{},SaturationModel::Tube,true);
                float* r[]={b.data()};e.process(r,1,change);
                for(unsigned i=change;i<length;i+=19)
                {
                    e.requestFactor(to);
                    float* s[]={b.data()+i};e.process(s,1,std::min(19u,length-i));
                }
                check(a==b,"Live factor partition invariance");
                bool finite=true; float maxStep=0;
                for(unsigned i=1;i<length;++i)
                {
                    finite=finite&&std::isfinite(a[i]);
                    maxStep=std::max(maxStep,std::abs(a[i]-a[i-1]));
                }
                check(finite && maxStep<.05f,"Live factor bounded step for reference sine");
                a=x;e.prepare(48000,from,{0,0,0,1,0},SaturationModel::Tube,true);
                e.process(p,1,change);e.requestFactor(to);e.process(q,1,length-change);
                bool exact=true;
                for(unsigned i=0;i<length;++i)exact=exact&&a[i]==(i<e.latency?0:x[i-e.latency]);
                check(exact,"Live factor preserves exact aligned dry with zero mix");
            }
        {
            SaturationEngine e;
            e.prepare(48000,SaturationFactor::x2,{},SaturationModel::Tube,true);
            std::array<float,4096> a {};float* p[]={a.data()};
            e.requestFactor(SaturationFactor::x8);e.process(p,1,1000);
            e.requestFactor(SaturationFactor::x4);e.process(p,1,4096);e.process(p,1,4096);
            check(e.activeFactor()==4 && !e.factorTransitioning(),"Newest factor request eventually wins");
        }
        // Regression: large finite dry samples must not cancel the fully wet
        // signal, nor produce infinities at the float conversion boundary.
        {
            SaturationEngine e;
            std::array<float, 4096> a {};
            float* p[] = {a.data()};
            a.fill (std::numeric_limits<float>::max());
            e.prepare (48000, SaturationFactor::x2, {0,0,0,1,12}, SaturationModel::Tube, true);
            e.process (p,1,static_cast<unsigned> (a.size()));
            check (a.back() == std::numeric_limits<float>::max(), "Finite extreme gain saturates at float representable range");
            a.fill (std::numeric_limits<float>::max());
            e.prepare (48000, SaturationFactor::x2, {}, SaturationModel::Tube, true);
            e.process (p,1,static_cast<unsigned> (a.size()));
            check (std::isfinite (a.back()) && a.back() > 0.0001f && a.back() < 1.f, "Fully wet endpoint preserves small residual for huge dry input");
        }
        // Exercise all 72 rate/factor/model combinations with independent
        // channel state, variable partitions and extreme valid controls.
        for (double rate : {44100.,48000.,88200.,96000.,176400.,192000.})
            for (auto factor : {SaturationFactor::x2,SaturationFactor::x4,SaturationFactor::x8})
                for (auto model : {SaturationModel::Tube,SaturationModel::Tape,SaturationModel::Transformer,SaturationModel::Clean})
                {
                    SaturationEngine e;
                    std::array<float,2048> input {}, whole {}, split {}, silent {};
                    for (unsigned i=0;i<input.size();++i)
                        input[i]=static_cast<float> (.7*std::sin (.31*i)+.2*std::cos (.071*i));
                    const SaturationTargets targets {24,.63,-.71,.89,12};
                    whole=input; split=input;
                    e.prepare(rate,factor,targets,model,true);
                    float* p[]={whole.data(),silent.data()};
                    e.process(p,2,static_cast<unsigned>(whole.size()));
                    e.prepare(rate,factor,targets,model,true);
                    for(unsigned i=0;i<split.size();i+=17)
                    {
                        float* q[]={split.data()+i};
                        e.process(q,1,std::min(17u,static_cast<unsigned>(split.size())-i));
                    }
                    bool finite=true, noLeak=true;
                    for(unsigned i=0;i<whole.size();++i)
                    { finite=finite&&std::isfinite(whole[i]); noLeak=noLeak&&silent[i]==0; }
                    check(finite && noLeak && whole==split,"Rate/factor/model matrix: finite, isolated, partition invariant");
                }
        for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.})
        {
            SaturationEngine e; e.prepare(rate,SaturationFactor::x2,{},SaturationModel::Tube,true);
            std::array<float,256> a {};float* p[]={a.data()};
            double sum=0;unsigned size=static_cast<unsigned>(rate*2);
            for(unsigned i=0;i<size;i+=256){const auto k=std::min(256u,size-i);for(unsigned j=0;j<k;++j)a[j]=.5f;e.process(p,1,k);sum=a[k-1];}
            check(std::abs(sum)<1e-8,"Composite DC rejection at all base rates");
        }
    }
}
#ifdef SYNTHCAT_ENGINE_STANDALONE
#include <iostream>
int main(){int checks=0,failures=0;runEngineChecks([&](bool ok,const char* msg){++checks;if(!ok){++failures;std::cerr<<msg<<'\n';}});std::cout<<checks<<" checks, "<<failures<<" failures\n";return failures!=0;}
#else
#include "SynthCatTest.h"
#include "AllocationTracker.h"
class SaturationEngineTests final : public synthcat::test::SynthCatTest
{
public:
    SaturationEngineTests():SynthCatTest("Phase 5: composite saturation engine"){}
    void runTest() override
    {
        begin("Aligned dry, active wet, transitions and stream invariants");runEngineChecks([this](bool ok,const char* msg){expect(ok,msg);});
        begin("Allocation tracking");if(!synthcat::test::trackingAvailable()){skip("Allocation tracker unavailable");return;}
        using namespace synthcat::dsp;
        SaturationEngine e;e.prepare(48000,SaturationFactor::x8,{},SaturationModel::Tube,true);
        std::array<float,512> a {};a.fill(.5f);float* p[]={a.data()};
        synthcat::test::ScopedAllocationCounter counter;e.setTargets({12,.5,.5,.5,-6},SaturationModel::Clean,true);e.requestFactor(SaturationFactor::x2);for(int i=0;i<6;++i)e.process(p,1,512);const auto allocations=counter.finish();expect(allocations==0,"No tracked allocations in composite engine");
    }
};
static SaturationEngineTests saturationEngineTests;
#endif
