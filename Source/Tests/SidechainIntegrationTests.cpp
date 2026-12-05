#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"
#include "TestModules.h"
#include <algorithm>
#include <memory>

namespace
{
    using namespace synthcat::dsp;
    using namespace synthcat::test;
    using H = SidechainHistory;
    float signal (int t) noexcept { return float (t % 127 + 1) / 256.0f; }
    float key (int t) noexcept { return 0.5f + signal (t); }

    // Test-only consumer. No allocations or test-framework calls inside audio.
    // The absolute test clock deliberately survives module resets on reorder.
    class SidechainProbe final : public ProcessingModule
    {
    public:
        SidechainProbe (int aux, int before, int after) : auxChannels (aux), d0 (before), d1 (after) {}
        void prepare (double, int, int nc) override { mainChannels = nc; clock = errors = legacyCalls = 0; lastDelay = -1; }
        void reset() noexcept override {}
        bool usesSidechain() const noexcept override { return true; }
        void process (float* const*, int, int) noexcept override { ++legacyCalls; }
        void processWithSidechain (float* const*, int nc, int n, const SidechainContext& context) noexcept override
        {
            const int d = context.precedingLatencySamples();
            lastDelay = d;
            if (nc != mainChannels || (d != d0 && d != d1)) ++errors;
            for (int i = 0; i < n; ++i)
            {
                const int t = clock + i - d;
                const H::Sample pre = t < 0 ? H::Sample{} : H::Sample {signal(t), nc == 2 ? -signal(t) : signal(t), unsigned(nc)};
                const H::Sample ext = t < 0 || auxChannels == 0 ? H::Sample{} :
                    H::Sample {key(t), auxChannels == 2 ? -key(t) : key(t), unsigned(auxChannels)};
                const auto eq = [](H::Sample a, H::Sample b) noexcept
                { return a.left == b.left && a.right == b.right && a.channels == b.channels; };
                if (!eq(context.read(H::Source::pre,i),pre)) ++errors;
                if (!eq(context.read(H::Source::external,i),ext)) ++errors;
            }
            if (context.read(H::Source::pre,n).channels != 0) ++errors;
            clock += n;
        }
        int clock = 0, errors = 0, legacyCalls = 0, lastDelay = -1;
    private:
        int mainChannels = 0, auxChannels, d0, d1;
    };

    juce::AudioChannelSet channels (int n)
    {
        if (n == 0) return juce::AudioChannelSet::disabled();
        return n == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
    }
}

class SidechainIntegrationTests final : public synthcat::test::SynthCatTest
{
public:
    SidechainIntegrationTests() : SynthCatTest ("Phase 8.0b: shared sidechain integration") {}
    void runTest() override
    {
        begin ("Optional bus layouts and unchanged default");
        {
            auto p = std::make_unique<SynthCatProcessor>();
            expectEquals (p->getBusCount(true),2);
            expectEquals (p->getBusCount(false),1);
            expectEquals (p->getMainBusNumInputChannels(),2);
            expectEquals (p->getChannelCountOfBus(true,1),0);
            for (int main : {1,2}) for (int aux : {0,1,2})
            {
                auto l=p->getBusesLayout(); l.inputBuses.set(0,channels(main)); l.outputBuses.set(0,channels(main));
                l.inputBuses.set(1,channels(aux));
                expect(p->isBusesLayoutSupported(l));
                expect(p->setBusesLayout(l));
                expectEquals(p->getTotalNumInputChannels(),main+aux);
                expectEquals(p->getTotalNumOutputChannels(),main);
                auto invalid=l; invalid.inputBuses.set(1,juce::AudioChannelSet::create5point1());
                expect(!p->isBusesLayoutSupported(invalid));
                invalid=l; invalid.outputBuses.set(0,channels(3-main));
                expect(!p->isBusesLayoutSupported(invalid));
            }
        }

        begin ("Host buffer isolation, delayed PRE/external and unchanged output");
        for (int lookahead : {0,10}) for (int main : {1,2}) for (int aux : {0,1,2})
        {
            auto p=std::make_unique<SynthCatProcessor>();
            auto l=p->getBusesLayout();
            l.inputBuses.set(0,channels(main)); l.outputBuses.set(0,channels(main)); l.inputBuses.set(1,channels(aux));
            expect(p->setBusesLayout(l));
            auto* la=p->apvts.getParameter(synthcat::params::id::compressorLookahead);
            la->setValueNotifyingHost(la->convertTo0to1(float(lookahead)));
            const int extra=lookahead*48;
            auto probe=std::make_unique<SidechainProbe>(aux,112+extra,112+extra);
            auto* observed=probe.get();
            expect(p->getChain().addModule({"sc_probe","Probe",Anchor::None,true},std::move(probe))>=0);
            p->setRateAndBufferSizeDetails(48000,5003); p->prepareToPlay(48000,5003);
            expectEquals(p->getLatencySamples(),2376+extra);
            juce::MidiBuffer midi;
            int clock=0, mismatch=0;
            for (int n : {1,7,5003,64,2048,5003})
            {
                juce::AudioBuffer<float> b(main+aux,n);
                for (int i=0;i<n;++i)
                {
                    b.setSample(0,i,signal(clock+i));
                    if(main==2)b.setSample(1,i,-signal(clock+i));
                    if(aux>0)b.setSample(main,i,key(clock+i));
                    if(aux==2)b.setSample(main+1,i,-key(clock+i));
                }
                p->processBlock(b,midi);
                for(int i=0;i<n;++i)
                {
                    const int t=clock+i-2376-extra;
                    const float expected=t<0?0.f:signal(t);
                    if(b.getSample(0,i)!=expected)++mismatch;
                    if(main==2&&b.getSample(1,i)!=-expected)++mismatch;
                    if(aux>0&&b.getSample(main,i)!=key(clock+i))++mismatch;
                    if(aux==2&&b.getSample(main+1,i)!=-key(clock+i))++mismatch;
                }
                clock+=n;
            }
            expectEquals(mismatch,0);
            expectEquals(observed->errors,0);
            expectEquals(observed->legacyCalls,0);
            expectEquals(observed->clock,clock);
            expectEquals(observed->lastDelay,112+extra);
            p->releaseResources();
        }

        begin ("Auxiliary-only signal cannot reach output or main peak meters");
        {
            auto p=std::make_unique<SynthCatProcessor>();
            auto l=p->getBusesLayout();
            l.inputBuses.set(0,channels(1));l.outputBuses.set(0,channels(1));l.inputBuses.set(1,channels(2));
            expect(p->setBusesLayout(l));
            p->prepareToPlay(48000,5003);
            juce::AudioBuffer<float> b(3,5003);b.clear();
            juce::FloatVectorOperations::fill(b.getWritePointer(1),0.75f,5003);
            juce::FloatVectorOperations::fill(b.getWritePointer(2),-0.5f,5003);
            juce::MidiBuffer midi;p->processBlock(b,midi);
            expectEquals(b.getMagnitude(0,0,5003),0.f);
            expectEquals(p->inputPeak.take(),0.f);
            expectEquals(p->outputPeak.take(),0.f);
            expectEquals(b.getSample(1,5002),0.75f);
            expectEquals(b.getSample(2,5002),-0.5f);
            // Defensive host-buffer check: enabled auxiliary bus but insufficient
            // backing channels must not be dereferenced or treated as main.
            juce::AudioBuffer<float> shortBuffer(1,5003);shortBuffer.clear();
            p->processBlock(shortBuffer,midi);
            expectEquals(shortBuffer.getMagnitude(0,0,5003),0.f);
            p->releaseResources();
        }

        begin ("Active order prefix, warm bypass and continuous detector history");
        {
            ModuleChain chain;
            chain.addModule({"gain","Gain",Anchor::First,false},std::make_unique<ScaleModule>(2.f));
            chain.addModule({"d1","D1",Anchor::None,true},std::make_unique<DelayScaleModule>(112,1.f));
            auto a=std::make_unique<SidechainProbe>(2,112,37);auto* pa=a.get();
            chain.addModule({"a","A",Anchor::None,true},std::move(a));
            chain.addModule({"d2","D2",Anchor::None,true},std::make_unique<DelayScaleModule>(37,1.f));
            auto b=std::make_unique<SidechainProbe>(2,149,0);auto* pb=b.get();
            chain.addModule({"b","B",Anchor::None,true},std::move(b));
            chain.prepare(48000,2);
            juce::AudioBuffer<float> audio(2,5003),aux(2,5003);
            int clock=0;
            const auto run=[&](int n)
            {
                for(int i=0;i<n;++i){audio.setSample(0,i,signal(clock+i));audio.setSample(1,i,-signal(clock+i));
                    aux.setSample(0,i,key(clock+i));aux.setSample(1,i,-key(clock+i));}
                chain.process(audio.getArrayOfWritePointers(),2,n,{aux.getReadPointer(0),aux.getReadPointer(1)});
                clock+=n;
            };
            run(5003);
            expectEquals(pa->lastDelay,112);expectEquals(pb->lastDelay,149);
            chain.setModuleBypass("d1",true);chain.setModuleBypass("a",true);chain.setGlobalBypass(true);
            expect(chain.requestOrder(juce::StringArray{"gain","b","d2","a","d1"}));
            run(7);run(5003);
            expect(!chain.isTransitioning());
            expectEquals(pa->lastDelay,37);expectEquals(pb->lastDelay,0);
            expectEquals(chain.getLatencySamples(),149);
            expectEquals(pa->clock,clock);expectEquals(pb->clock,clock);
            expectEquals(pa->errors+pb->errors,0);expectEquals(pa->legacyCalls+pb->legacyCalls,0);
            expectEquals(audio.getSample(0,5002),signal(clock-1-149)); // globally bypassed aligned main
            chain.setGlobalBypass(false);
            run(5003);
            expectEquals(audio.getSample(0,5002),2.f*signal(clock-1-149));
            expectEquals(pa->errors+pb->errors,0);
        }

        begin ("No callback allocation with auxiliary input and a consuming module");
        if(!trackingAvailable()) { skip("allocation tracking unavailable"); return; }
        auto p=std::make_unique<SynthCatProcessor>();
        auto l=p->getBusesLayout();l.inputBuses.set(1,channels(2));expect(p->setBusesLayout(l));
        p->getChain().addModule({"sc_probe","Probe",Anchor::None,true},std::make_unique<SidechainProbe>(2,112,112));
        p->prepareToPlay(48000,5003);
        juce::AudioBuffer<float> b(4,5003);b.clear();juce::MidiBuffer midi;
        long allocations=0;
        {
            ScopedAllocationCounter counter;
            p->processBlock(b,midi);
            allocations=counter.finish();
        }
        expectEquals(allocations,0L);
        p->releaseResources();
    }
};
static SidechainIntegrationTests sidechainIntegrationTests;
