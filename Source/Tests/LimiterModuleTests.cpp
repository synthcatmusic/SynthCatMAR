#include "DSP/Limiter/LimiterModule.h"
#include "DSP/Chain/ModuleChain.h"
#include "DSP/Chain/GainModule.h"
#include "AllocationTracker.h"
#include "SynthCatTest.h"
#include <memory>
#include <cmath>
#include <limits>

namespace
{
    using namespace synthcat::dsp;
    constexpr int n=8193;
    float sample(int i,int ch)
    {
        return static_cast<float>((ch==0?1.4:.75)*std::sin(.19*i+.4*ch));
    }
    void fill(juce::AudioBuffer<float>& b)
    {
        for(int ch=0;ch<b.getNumChannels();++ch)
            for(int i=0;i<b.getNumSamples();++i)b.setSample(ch,i,sample(i,ch));
    }
    void run(ModuleChain& chain,juce::AudioBuffer<float>& b,int chunk)
    {
        for(int i=0;i<b.getNumSamples();i+=chunk)
        {
            float* p[2]{b.getWritePointer(0,i),b.getNumChannels()==2?b.getWritePointer(1,i):nullptr};
            chain.process(p,b.getNumChannels(),juce::jmin(chunk,b.getNumSamples()-i));
        }
    }
}
class LimiterModuleTests final : public synthcat::test::SynthCatTest
{
public:
    LimiterModuleTests():SynthCatTest("Phase 6: limiter chain adapter"){}
    void runTest() override
    {
        begin("Fixed configuration, exact delay, mono/stereo and partition independence");
        for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.})
            for(int ch:{1,2})
            {
                auto a=std::make_unique<LimiterModule>();
                auto b=std::make_unique<LimiterModule>();
                a->prepare(rate,2048,ch);b->prepare(rate,64,ch);
                expect(a->isReady()&&b->isReady());
                const int latency=264+static_cast<int>(std::llround(rate*.020))+1040;
                expectEquals(a->getLatencySamples(),latency);
                expectEquals(b->getLatencySamples(),latency);
                juce::AudioBuffer<float> x(ch,n),y(ch,n);fill(x);fill(y);
                for(int i=0;i<n;i+=2048)
                {
                    float* p[2]{x.getWritePointer(0,i),ch==2?x.getWritePointer(1,i):nullptr};
                    a->process(p,ch,juce::jmin(2048,n-i));
                }
                for(int i=0;i<n;i+=63)
                {
                    float* p[2]{y.getWritePointer(0,i),ch==2?y.getWritePointer(1,i):nullptr};
                    b->process(p,ch,juce::jmin(63,n-i));
                }
                bool exact=true,finite=true,silent=true;
                for(int c=0;c<ch;++c)for(int i=0;i<n;++i)
                {
                    const auto v=x.getSample(c,i);
                    exact=exact&&v==y.getSample(c,i);
                    finite=finite&&std::isfinite(v)&&std::abs(v)<=a->reconstructionTarget();
                    if(i<latency)silent=silent&&v==0.f;
                }
                expect(exact&&finite&&silent);
                expect(x.getMagnitude(0,latency,n-latency)>0.1f,"active output not silent");
                a->reset();fill(x);
                a->process(x.getArrayOfWritePointers(),ch,latency);
                expectEquals(x.getMagnitude(0,0,latency),0.f);
            }
        begin("Final anchor after output gain, aligned warm bypass and global bypass");
        for(bool bypass:{false,true})
        {
            ModuleChain chain;
            std::atomic<float> outputDb{6.f};
            chain.addModule({"output_gain","Output Gain",Anchor::Last,false},
                            std::make_unique<GainModule>(&outputDb));
            auto m=std::make_unique<LimiterModule>();
            auto* probe=m.get();
            chain.addModule({"limiter","Limiter",Anchor::Last,true},std::move(m));
            chain.setModuleBypass("limiter",bypass);
            chain.prepare(48000.,2);
            expect(chain.getActiveOrder()==juce::StringArray{"output_gain","limiter"});
            expect(!chain.requestOrder({"limiter","output_gain"}));
            const int d=chain.getLatencySamples();
            expectEquals(d,2264);
            juce::AudioBuffer<float> audio(2,n);fill(audio);
            run(chain,audio,127);
            const float g=juce::Decibels::decibelsToGain(6.f);
            bool ok=true;
            for(int ch=0;ch<2;++ch)for(int i=0;i<n;++i)
            {
                const float v=audio.getSample(ch,i);
                if(i<d)ok=ok&&v==0.f;
                else if(bypass)ok=ok&&std::abs(v-sample(i-d,ch)*g)<1.e-6f;
                else ok=ok&&std::isfinite(v)&&std::abs(v)<=probe->reconstructionTarget();
            }
            expect(ok,"active limiter sees positive output gain; bypass is aligned");
            if(!bypass)
            {
                // Check the emitted sample record. Abrupt truncation changes
                // reconstruction at the end, so feed the detector continuously
                // and only check frames whose entire support is inside record.
                LimiterPeakDetector detector;
                double peak=0.;
                for(int ch=0;ch<2;++ch)
                {
                    detector.prepare();
                    for(int i=0;i<n;++i)
                    {
                        const auto f=detector.process(audio.getSample(ch,i));
                        peak=std::max(peak,f.truePeak);
                    }
                }
                expect(peak<=probe->reconstructionTarget(),"active output FIR grid");
            }
            chain.setGlobalBypass(true);
            fill(audio);run(chain,audio,256);
            bool aligned=true;
            for(int ch=0;ch<2;++ch)for(int i=d+1024;i<n;++i)
                aligned=aligned&&audio.getSample(ch,i)==sample(i-d,ch);
            expect(aligned,"settled global bypass returns aligned original");
            expectEquals(chain.getLatencySamples(),d);
        }
        begin("Unsupported format explicitly unavailable and passes through");
        {
            auto m=std::make_unique<LimiterModule>();
            m->prepare(32000.,64,2);
            expect(!m->isReady());expectEquals(m->getLatencySamples(),0);
            juce::AudioBuffer<float> audio(2,64);fill(audio);
            m->process(audio.getArrayOfWritePointers(),2,64);
            expectEquals(audio.getSample(0,63),sample(63,0));
            m->prepare(48000.,64,2);expect(m->isReady());
            m->prepare(std::numeric_limits<double>::quiet_NaN(),64,2);
            expect(!m->isReady());expectEquals(m->getLatencySamples(),0);
        }
        begin("Allocation tracking: warm bypass, active process and reset");
        if(!synthcat::test::trackingAvailable())
        {
            skip("allocation tracking unavailable on this build");return;
        }
        logMessage("  allocation tracking coverage: "+juce::String(synthcat::test::allocationCoverageDescription()));
        {
            ModuleChain chain;
            auto m=std::make_unique<LimiterModule>();auto* probe=m.get();
            chain.addModule({"limiter","Limiter",Anchor::Last,true},std::move(m));
            chain.prepare(48000.,2);
            juce::AudioBuffer<float> audio(2,256);
            long allocations=0;
            for(int i=0;i<32;++i)
            {
                fill(audio);
                if(i%8==0)chain.setModuleBypass("limiter",(i/8)%2==0);
                auto* p=audio.getArrayOfWritePointers();
                synthcat::test::ScopedAllocationCounter counter;
                chain.process(p,2,256);
                allocations+=counter.finish();
            }
            synthcat::test::ScopedAllocationCounter counter;
            probe->reset();
            allocations+=counter.finish();
            expectEquals(allocations,0L);
        }
    }
};
static LimiterModuleTests limiterModuleTests;
