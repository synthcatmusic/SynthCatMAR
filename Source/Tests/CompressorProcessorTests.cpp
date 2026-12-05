#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"
#include <cmath>

class CompressorProcessorTests final : public synthcat::test::SynthCatTest
{
public:
    CompressorProcessorTests():SynthCatTest ("Phase 7: registered compressor") {}
    void runTest() override
    {
        namespace id = synthcat::params::id;
        const auto set=[](SynthCatProcessor& p,const char* key,float value)
        {
            auto* param=p.apvts.getParameter(key);
            param->setValueNotifyingHost(param->convertTo0to1(value));
        };
        const auto raw=[](SynthCatProcessor& p,const char* key){return p.apvts.getRawParameterValue(key)->load();};
        constexpr int latency=2376,n=16384;
        const auto fill=[](juce::AudioBuffer<float>& b)
        {
            for(int i=0;i<b.getNumSamples();++i)
            {
                b.setSample(0,i,.5f);
                if(b.getNumChannels()==2) b.setSample(1,i,.25f);
            }
        };
        juce::MidiBuffer midi;
        begin ("Default warm bypass, zero added latency, enabled steady-state linked compression and bypass alignment");
        {
            SynthCatProcessor p;
            expect (p.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","output_gain","limiter"});
            expectEquals(raw(p,id::compressorBypass),1.f);
            synthcat::dynamics::CompressorTelemetry::Snapshot gr;
            expect(!p.readCompressorTelemetry(gr));
            synthcat::dynamics::CompressorHistory::Snapshot history;
            expect(!p.readCompressorHistory(history));
            set(p,id::compressorThreshold,-20.f);
            set(p,id::compressorRatio,4.f);
            set(p,id::compressorKnee,0.f);
            set(p,id::compressorAttack,1.f);
            p.setRateAndBufferSizeDetails(48000,512);p.prepareToPlay(48000,512);
            expectEquals(p.getLatencySamples(),latency);
            juce::AudioBuffer<float> audio(2,n);fill(audio);p.processBlock(audio,midi);
            bool exact=true;
            for(int i=0;i<n;++i)
                exact=exact && audio.getSample(0,i)==(i<latency?0.f:.5f) && audio.getSample(1,i)==(i<latency?0.f:.25f);
            expect(exact,"default bypass preserves delayed dry signal");
            expect(p.readCompressorTelemetry(gr),"warm bypass still updates wet GR");
            const auto bypassSequence=gr.sequence;
            const float expectedGr=static_cast<float>(15.0*std::log10(5.0));
            expectWithinAbsoluteError(gr.leftDb,expectedGr,.006f);
            expectEquals(gr.leftDb,gr.rightDb);
            expect(p.readCompressorHistory(history));
            expectEquals(static_cast<int>(history.count),n/480);
            expectWithinAbsoluteError(history.secondsPerBin,.010,1e-12);
            if(history.count)
            {
                const auto& last=history.bins[history.count-1];
                expectEquals(last.input[0],.5f);expectEquals(last.input[1],.25f);
                expectWithinAbsoluteError(last.output[0],.1f*std::pow(5.f,.25f),2e-6f);
                expectWithinAbsoluteError(last.output[1],.05f*std::pow(5.f,.25f),2e-6f);
                expectWithinAbsoluteError(-20.f*std::log10(last.gain[0]),expectedGr,.006f);
            }
            set(p,id::compressorBypass,0.f);fill(audio);p.processBlock(audio,midi);
            const float expected=.1f*std::pow(5.f,.25f);
            expectWithinAbsoluteError(audio.getSample(0,n-1),expected,2e-6f);
            expectWithinAbsoluteError(audio.getSample(1,n-1),expected*.5f,2e-6f);
            expect(p.readCompressorTelemetry(gr)&&gr.sequence!=bypassSequence);
            expectWithinAbsoluteError(gr.leftDb,expectedGr,.006f);
            set(p,id::compressorMix,0.f);fill(audio);p.processBlock(audio,midi);
            expectEquals(audio.getSample(0,n-1),.5f);
            expect(p.readCompressorTelemetry(gr));
            expectWithinAbsoluteError(gr.leftDb,expectedGr,.006f);
            set(p,id::compressorMix,100.f);
            set(p,id::globalBypass,1.f);fill(audio);p.processBlock(audio,midi);
            expectEquals(audio.getSample(0,n-1),.5f);
            expectEquals(p.getLatencySamples(),latency);
            p.releaseResources();
            expect(!p.readCompressorTelemetry(gr)&&gr.sequence==0);
            expect(!p.readCompressorHistory(history)&&history.count==0);
        }
        begin ("Current state round-trip and genuine pre-compressor v3 state defaults");
        {
            SynthCatProcessor p;
            set(p,id::compressorBypass,0.f);set(p,id::compressorThreshold,-32.f);
            set(p,id::compressorDetector,1.f);set(p,id::compressorMix,37.f);
            set(p,id::compressorScHpEnabled,1.f);set(p,id::compressorScHpHz,123.f);
            set(p,id::compressorScLpEnabled,1.f);set(p,id::compressorScLpHz,8000.f);
            expect(p.getChain().requestOrder({"input_gain","compressor","saturation","transient_shaper","output_gain","limiter"}));
            juce::MemoryBlock state;p.getStateInformation(state);
            SynthCatProcessor restored;restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
            expectEquals(raw(restored,id::compressorBypass),0.f);
            expectWithinAbsoluteError(raw(restored,id::compressorThreshold),-32.f,1e-5f);
            expectEquals(raw(restored,id::compressorDetector),1.f);
            expectWithinAbsoluteError(raw(restored,id::compressorMix),37.f,1e-5f);
            expectEquals(raw(restored,id::compressorScHpEnabled),1.f);expectWithinAbsoluteError(raw(restored,id::compressorScHpHz),123.f,.01f);
            expectEquals(raw(restored,id::compressorScLpEnabled),1.f);expectWithinAbsoluteError(raw(restored,id::compressorScLpHz),8000.f,.01f);
            expect(restored.getChain().getRequestedOrder()==juce::StringArray{"input_gain","compressor","saturation","transient_shaper","output_gain","limiter"});
            juce::XmlElement old("SYNTHCAT_STATE");old.setAttribute("stateVersion",3);
            auto* gain=old.createNewChildElement("PARAM");gain->setAttribute("id","input_gain");gain->setAttribute("value",3.0);
            old.createNewChildElement("CHAIN")->setAttribute("order","input_gain,saturation,output_gain,limiter");
            juce::AudioProcessor::copyXmlToBinary(old,state);
            restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
            expectEquals(raw(restored,id::compressorBypass),1.f);
            expectWithinAbsoluteError(raw(restored,id::compressorThreshold),-18.f,1e-5f);
            expectEquals(raw(restored,id::compressorDetector),0.f);
            expectWithinAbsoluteError(raw(restored,id::compressorMix),100.f,1e-5f);
            expectEquals(raw(restored,id::compressorScHpEnabled),0.f);expectWithinAbsoluteError(raw(restored,id::compressorScHpHz),80.f,.01f);
            expectEquals(raw(restored,id::compressorScLpEnabled),0.f);expectWithinAbsoluteError(raw(restored,id::compressorScLpHz),12000.f,.01f);
            expectWithinAbsoluteError(raw(restored,id::inputGain),3.f,1e-5f);
            expect(restored.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","output_gain","limiter"});
        }
        begin ("Active mono and stereo processor automation: finite output and tracked allocations");
        if (!synthcat::test::trackingAvailable()) { skip ("allocation tracking is not available on this platform/build"); return; }
        for(int nc:{1,2})
        {
            SynthCatProcessor p;
            auto layout=p.getBusesLayout();
            layout.inputBuses.set(0,nc==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());
            layout.outputBuses.set(0,nc==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());
            expect(p.setBusesLayout(layout));
            set(p,id::compressorBypass,0.f);
            p.setRateAndBufferSizeDetails(48000,257);p.prepareToPlay(48000,257);
            juce::AudioBuffer<float> b(nc,257);
            long allocations=0;bool finite=true;
            for(int block=0;block<40;++block)
            {
                set(p,id::compressorThreshold,-10.f-static_cast<float>(block));
                set(p,id::compressorDetector,static_cast<float>(block%2));
                set(p,id::compressorMix,static_cast<float>(block*2));
                set(p,id::compressorStereoLink,100.f-static_cast<float>(block));
                fill(b);
                synthcat::test::ScopedAllocationCounter counter;
                p.processBlock(b,midi);
                allocations+=counter.finish();
                for(int ch=0;ch<nc;++ch)for(int i=0;i<b.getNumSamples();++i)
                    finite=finite&&std::isfinite(b.getSample(ch,i));
            }
            expect(finite);expectEquals(allocations,0L);expectEquals(p.getLatencySamples(),latency);
            p.releaseResources();
        }
    }
};
static CompressorProcessorTests compressorProcessorTests;
