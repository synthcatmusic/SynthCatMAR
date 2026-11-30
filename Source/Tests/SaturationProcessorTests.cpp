#include "../DSP/Saturation/SaturationReferenceTable.h"
#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"
#include <cmath>

class SaturationProcessorTests final : public synthcat::test::SynthCatTest
{
public:
    SaturationProcessorTests() : SynthCatTest ("Phase 5: saturation host integration") {}
    void runTest() override
    {
        namespace id = synthcat::params::id;
        const auto set = [](SynthCatProcessor& p, const char* key, float v)
        {
            auto* param = p.apvts.getParameter (key);
            param->setValueNotifyingHost (param->convertTo0to1 (v));
        };
        constexpr int n = 8192;
        constexpr int delay = 2376;
        begin ("Host parameters, default aligned bypass, active wet, global bypass");
        for (int factor = 0; factor < 3; ++factor)
        {
            SynthCatProcessor p;
            set (p, id::saturationFactor, static_cast<float> (factor));
            p.setRateAndBufferSizeDetails (48000, 256);
            p.prepareToPlay (48000, 256);
            expectEquals (p.getLatencySamples(), delay);
            expectEquals (static_cast<int> (p.getActiveSaturationFactor().load()), 2 << factor);
            set (p, id::saturationFactor, static_cast<float> ((factor+1)%3));
            expectEquals (static_cast<int> (p.getActiveSaturationFactor().load()), 2 << factor);
            expect (p.apvts.getRawParameterValue (id::saturationBypass)->load() >= .5f);
            expect (!p.apvts.getParameter (id::saturationFactor)->isAutomatable());
            juce::AudioBuffer<float> b (2, n);
            juce::MidiBuffer midi;
            const auto sample = [](int i){ return .7f*static_cast<float> (std::sin (.13*i)); };
            const auto fill = [&] { for (int i=0;i<n;++i) { b.setSample (0,i,sample(i)); b.setSample (1,i,0); } };
            fill(); p.processBlock (b,midi);
            bool exact=true;
            for (int i=0;i<n;++i) exact=exact && b.getSample (0,i)==(i<delay?0.f:sample(i-delay)) && b.getSample (1,i)==0;
            expect (exact, "Default bypass preserves delayed samples exactly");
            expectEquals (static_cast<int> (p.getActiveSaturationFactor().load()), 2 << ((factor+1)%3));
            set (p,id::saturationBypass,0); set (p,id::saturationDrive,12);
            fill(); p.processBlock (b,midi);
            expect (std::abs (b.getSample (0,delay+2048)-sample(2048))>.001f);
            expectEquals (b.getMagnitude (1,0,n),0.f);
            set (p,id::globalBypass,1);
            fill(); p.processBlock (b,midi);
            exact=true; for(int i=delay+2048;i<n;++i) exact=exact && b.getSample (0,i)==sample(i-delay);
            expect (exact, "Global bypass remains aligned");
            expectEquals (p.getLatencySamples(),delay);
            p.releaseResources();
            expectEquals (static_cast<int> (p.getActiveSaturationFactor().load()), 0);
        }

        begin ("State round trip and legacy defaults");
        SynthCatProcessor p;
        set(p,id::saturationDrive,12);set(p,id::saturationModel,2);set(p,id::saturationBypass,0);
        set(p,id::saturationAutoGain,1);
        juce::MemoryBlock state; p.getStateInformation(state);
        SynthCatProcessor restored; restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        expectWithinAbsoluteError(restored.apvts.getRawParameterValue(id::saturationDrive)->load(),12.f,.001f);
        expectEquals(restored.apvts.getRawParameterValue(id::saturationModel)->load(),2.f);
        expectEquals(restored.apvts.getRawParameterValue(id::saturationBypass)->load(),0.f);
        expectEquals(restored.apvts.getRawParameterValue(id::saturationAutoGain)->load(),1.f);
        juce::XmlElement legacy("SYNTHCAT_STATE"); legacy.setAttribute("stateVersion",3);
        juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary(legacy,old);
        restored.setStateInformation(old.getData(),static_cast<int>(old.getSize()));
        expectEquals(restored.apvts.getRawParameterValue(id::saturationBypass)->load(),1.f);
        expectEquals(restored.apvts.getRawParameterValue(id::saturationDrive)->load(),0.f);
        expectEquals(restored.apvts.getRawParameterValue(id::saturationAutoGain)->load(),0.f);

        begin ("Auto gain works with no editor, matches reference RMS and preserves latency");
        {
            SynthCatProcessor rig;
            set(rig,id::saturationBypass,0);set(rig,id::saturationDrive,12);
            set(rig,id::saturationAutoGain,1);
            rig.setRateAndBufferSizeDetails(48000,512);rig.prepareToPlay(48000,512);
            juce::AudioBuffer<float> audio(2,48000);juce::MidiBuffer midi;
            for(int i=0;i<audio.getNumSamples();++i)
                for(int ch=0;ch<2;++ch)audio.setSample(ch,i,.5f*static_cast<float>(std::sin(2*3.14159265358979323846*1000*i/48000)));
            rig.processBlock(audio,midi);
            double energy=0;
            for(int i=24000;i<48000;++i)energy+=static_cast<double>(audio.getSample(0,i))*audio.getSample(0,i);
            expect(std::abs(10*std::log10(energy/24000/.125))<.1,"Reference sine RMS within 0.1 dB");
            expectEquals(rig.getLatencySamples(),2376);
            rig.releaseResources();
        }
        begin ("Restored saturation state: startup gain and finite tail");
        {
            SynthCatProcessor original;
            set(original,id::saturationBypass,0);
            set(original,id::saturationDrive,12);
            set(original,id::saturationFactor,0);
            set(original,id::saturationAutoGain,1);
            juce::MemoryBlock preset;original.getStateInformation(preset);
            SynthCatProcessor enabled, disabled;
            enabled.setStateInformation(preset.getData(),static_cast<int>(preset.getSize()));
            disabled.setStateInformation(preset.getData(),static_cast<int>(preset.getSize()));
            set(disabled,id::saturationAutoGain,0);
            constexpr int block=4096;
            enabled.setRateAndBufferSizeDetails(48000,block);enabled.prepareToPlay(48000,block);
            disabled.setRateAndBufferSizeDetails(48000,block);disabled.prepareToPlay(48000,block);
            juce::AudioBuffer<float> a(2,block),b(2,block);juce::MidiBuffer midi;
            const auto expectedGain=synthcat::dsp::saturationReferenceTable().gain({12,1,0,1,0},synthcat::dsp::SaturationModel::Tube);
            for(int i=0;i<block;++i)
                for(int ch=0;ch<2;++ch)
                {
                    const float x=.5f*static_cast<float>(std::sin(.13*i));
                    a.setSample(ch,i,x);b.setSample(ch,i,x);
                }
            enabled.processBlock(a,midi);disabled.processBlock(b,midi);
            bool matches=true;
            for(int i=0;i<block;++i)
                matches=matches&&std::abs(a.getSample(0,i)-expectedGain*b.getSample(0,i))<2e-6;
            expect(matches&&a.getMagnitude(0,2376,block-2376)>.001f,"Restored compensation is active at first output");
            expectEquals(enabled.getLatencySamples(),2376);
            // Drive the asymmetric model, then feed silence. The 2 Hz DC filter
            // has a decaying tail; its reported 6 s is a conservative horizon.
            for(int j=0;j<1;++j)
            {
                for(int ch=0;ch<2;++ch)
                    for(int i=0;i<block;++i)a.setSample(ch,i,.5f);
                enabled.processBlock(a,midi);
            }
            bool finite=true;float tail=0;
            for(int j=0;j<24;++j)
            {
                a.clear();enabled.processBlock(a,midi);
                for(int i=0;i<block;++i)
                    finite=finite&&std::isfinite(a.getSample(0,i));
                tail=a.getMagnitude(0,0,block);
            }
            expect(finite&&tail<1e-8f,"DC tail decays below -160 dBFS after about two seconds");
            expect(enabled.getTailLengthSeconds()>=2.);
            enabled.releaseResources();disabled.releaseResources();
        }
        begin ("Active processing allocation tracking");
        if (!synthcat::test::trackingAvailable()) { skip ("Allocation tracker unavailable"); return; }
        set(p,id::saturationBypass,0); p.setRateAndBufferSizeDetails(48000,512);p.prepareToPlay(48000,512);
        juce::AudioBuffer<float> buffer(2,512); buffer.clear();juce::MidiBuffer midi;
        synthcat::test::ScopedAllocationCounter counter;
        p.processBlock(buffer,midi);
        const auto allocations=counter.finish();
        expectEquals(allocations,0L);
        p.releaseResources();
    }
};
static SaturationProcessorTests saturationProcessorTests;
