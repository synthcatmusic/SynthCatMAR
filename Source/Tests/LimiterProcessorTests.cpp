#include "PluginProcessor.h"
#include "DSP/TruePeakMeter/LimiterPeakDetector.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"
#include <cmath>

class LimiterProcessorTests final : public synthcat::test::SynthCatTest
{
public:
    LimiterProcessorTests():SynthCatTest("Phase 6: registered limiter"){}
    void runTest() override
    {
        namespace id=synthcat::params::id;
        const auto set=[](SynthCatProcessor& p,const char* key,float value)
        {
            auto* param=p.apvts.getParameter(key);
            param->setValueNotifyingHost(param->convertTo0to1(value));
        };
        constexpr int d=2376,n=8193;
        const auto sample=[](int i,int ch){return static_cast<float>((ch==0?.8:.4)*std::sin(.19*i+.4*ch));};
        const auto fill=[&](juce::AudioBuffer<float>& b)
        {
            for(int ch=0;ch<b.getNumChannels();++ch)
                for(int i=0;i<b.getNumSamples();++i)b.setSample(ch,i,sample(i,ch));
        };
        juce::MidiBuffer midi;
        begin("Registered final anchor, default bypass, active after output gain, host latency");
        {
            SynthCatProcessor p;
            expect(p.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","output_gain","limiter"});
            expect(!p.getChain().requestOrder({"input_gain","saturation","compressor","transient_shaper","limiter","output_gain"}));
            expectEquals(p.apvts.getRawParameterValue(id::limiterBypass)->load(),1.f);
            set(p,id::outputGain,6.f);
            p.setRateAndBufferSizeDetails(48000,256);p.prepareToPlay(48000,256);
            expectEquals(p.getLatencySamples(),d);
            juce::AudioBuffer<float> audio(2,n);fill(audio);
            p.processBlock(audio,midi);
            const float g=juce::Decibels::decibelsToGain(6.f);
            bool exact=true;
            for(int ch=0;ch<2;++ch)for(int i=0;i<n;++i)
                exact=exact&&std::abs(audio.getSample(ch,i)-(i<d?0.f:sample(i-d,ch)*g))<1e-6f;
            expect(exact,"bypassed output preserves aligned audio");
            set(p,id::limiterBypass,0.f);
            fill(audio);p.processBlock(audio,midi);
            // Exclude the dry/wet transition and filter history of it.
            synthcat::dsp::LimiterPeakDetector detector;
            double peak=0.;
            for(int ch=0;ch<2;++ch)
            {
                detector.prepare();
                for(int i=0;i<n;++i)
                {
                    const auto f=detector.process(audio.getSample(ch,i));
                    if(i>=2048)peak=std::max(peak,f.truePeak);
                }
            }
            expect(peak>0.1&&peak<=std::pow(10.,-1.2/20.),"finite FIR protection after output gain");
            set(p,id::globalBypass,1.f);
            fill(audio);p.processBlock(audio,midi);
            exact=true;
            for(int ch=0;ch<2;++ch)for(int i=d+1024;i<n;++i)
                exact=exact&&audio.getSample(ch,i)==sample(i-d,ch);
            expect(exact,"global bypass remains aligned");
            expectEquals(p.getLatencySamples(),d);
            p.releaseResources();
        }
        begin("Live limiter drive, trim, aligned wet history");
        {
            SynthCatProcessor p;
            set(p,id::limiterBypass,0.f);
            p.setRateAndBufferSizeDetails(48000,256);p.prepareToPlay(48000,256);
            juce::AudioBuffer<float> audio(2,8192);
            auto history=std::make_unique<synthcat::dsp::LimiterHistory::Snapshot>();
            auto render=[&]{
                for(int ch=0;ch<2;++ch)
                    for(int i=0;i<audio.getNumSamples();++i)
                        audio.setSample(ch,i,.25f*static_cast<float>(std::sin(.19*i)));
                p.processBlock(audio,midi);
            };
            render();
            expect(p.readLimiterHistory(*history)&&history->count>0);
            if(history->count>0)
                expectEquals(history->bins[history->count-1].totalGain,1.f);
            set(p,id::limiterDrive,18.f);render();
            expect(p.readLimiterHistory(*history)&&history->count>0);
            if(history->count>0)
            {
                const auto b=history->bins[history->count-1];
                expect(b.inputPeak>1.5f&&b.outputPeak<=std::pow(10.,-1.2/20.)&&b.totalGain<.7f);
            }
            set(p,id::limiterLookahead,20.f);
            set(p,id::limiterCeiling,-9.f);
            set(p,id::limiterRelease,20.f);set(p,id::limiterStereoLink,0.f);
            render();
            expect(p.readLimiterHistory(*history)&&history->count>0);
            if(history->count>0)
                expect(history->bins[history->count-1].outputPeak<=std::pow(10.,-9.2/20.));
            set(p,id::limiterLookahead,0.f);
            set(p,id::limiterOutputTrim,-12.f);render();
            expect(p.readLimiterHistory(*history)&&history->count>0);
            if(history->count>0)
                expect(history->bins[history->count-1].outputPeak<.25f);
            expectEquals(p.getLatencySamples(),d);
            p.releaseResources();
        }
        begin("Output trim survives local bypass; actual master history and global bypass");
        {
            using Flags=synthcat::dsp::ProcessingModule;
            SynthCatProcessor p;
            set(p,id::limiterDrive,18.f);set(p,id::limiterOutputTrim,-6.f);
            p.setRateAndBufferSizeDetails(48000,256);p.prepareToPlay(48000,256);
            juce::AudioBuffer<float> audio(2,8192);
            auto history=std::make_unique<synthcat::dsp::LimiterHistory::Snapshot>();
            auto render=[&]{
                for(int ch=0;ch<2;++ch)
                    for(int i=0;i<audio.getNumSamples();++i)audio.setSample(ch,i,.5f);
                p.processBlock(audio,midi);
            };
            render();
            const auto trim=juce::Decibels::decibelsToGain(-6.f);
            expectWithinAbsoluteError(audio.getSample(0,8191),.5f*trim,1e-6f);
            expectEquals(static_cast<juce::uint64>(p.limiterOutputStatus()),static_cast<juce::uint64>(Flags::LocalBypass));
            expect(p.readLimiterHistory(*history)&&history->count>0);
            if(history->count)
            {
                const auto b=history->bins[history->count-1];
                expect(b.flags==Flags::LocalBypass&&b.inputPeak>3.f);
                expectWithinAbsoluteError(b.outputPeak,.5f*trim,1e-6f);
            }
            set(p,id::limiterBypass,0.f);render();
            expectEquals(static_cast<juce::uint64>(p.limiterOutputStatus()),static_cast<juce::uint64>(Flags::Wet));
            expect(p.readLimiterHistory(*history)&&history->count>0);
            if(history->count)
            {
                const auto b=history->bins[history->count-1];
                expect(b.flags==Flags::Wet&&b.outputPeak==b.wetOutputPeak&&b.totalGain<.5f);
                expect(b.ceilingMin==b.ceilingMax&&b.ceilingMin<1.f);
            }
            set(p,id::globalBypass,1.f);render();
            expectEquals(audio.getSample(0,8191),.5f);
            expect((p.limiterOutputStatus()&Flags::GlobalBypass)!=0);
            expect(p.readLimiterHistory(*history)&&history->count>0);
            if(history->count)
            {
                const auto b=history->bins[history->count-1];
                expect((b.flags&Flags::GlobalBypass)!=0&&b.outputPeak==.5f);
            }
            expectEquals(p.getLatencySamples(),d);
            p.releaseResources();
            expectEquals(static_cast<juce::uint64>(p.limiterOutputStatus()),static_cast<juce::uint64>(Flags::Unavailable));
            expect(!p.readLimiterHistory(*history)&&history->count==0);
        }
        begin("State round trip and old state defaults");
        {
            SynthCatProcessor a,b;
            set(a,id::limiterBypass,0.f);
            set(a,id::limiterDrive,12.f);set(a,id::limiterOutputTrim,-6.f);
            set(a,id::limiterCeiling,-8.f);set(a,id::limiterRelease,450.f);set(a,id::limiterStereoLink,37.f);
            set(a,id::limiterLookahead,12.5f);
            juce::MemoryBlock state;a.getStateInformation(state);
            b.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
            expectEquals(b.apvts.getRawParameterValue(id::limiterBypass)->load(),0.f);
            expectWithinAbsoluteError(b.apvts.getRawParameterValue(id::limiterDrive)->load(),12.f,.001f);
            expectWithinAbsoluteError(b.apvts.getRawParameterValue(id::limiterOutputTrim)->load(),-6.f,.001f);
            expectWithinAbsoluteError(b.apvts.getRawParameterValue(id::limiterCeiling)->load(),-8.f,.001f);
            expectWithinAbsoluteError(b.apvts.getRawParameterValue(id::limiterRelease)->load(),450.f,.001f);
            expectWithinAbsoluteError(b.apvts.getRawParameterValue(id::limiterStereoLink)->load(),37.f,.001f);
            expectWithinAbsoluteError(b.apvts.getRawParameterValue(id::limiterLookahead)->load(),12.5f,.001f);
            juce::XmlElement old("SYNTHCAT_STATE");old.setAttribute("stateVersion",3);
            old.createNewChildElement("CHAIN")->setAttribute("order","input_gain,saturation,output_gain");
            juce::MemoryBlock legacy;juce::AudioProcessor::copyXmlToBinary(old,legacy);
            b.setStateInformation(legacy.getData(),static_cast<int>(legacy.getSize()));
            expectEquals(b.apvts.getRawParameterValue(id::limiterBypass)->load(),1.f);
            expectEquals(b.apvts.getRawParameterValue(id::limiterDrive)->load(),0.f);
            expectEquals(b.apvts.getRawParameterValue(id::limiterOutputTrim)->load(),0.f);
            expectEquals(b.apvts.getRawParameterValue(id::limiterCeiling)->load(),-1.f);
            expectEquals(b.apvts.getRawParameterValue(id::limiterRelease)->load(),150.f);
            expectEquals(b.apvts.getRawParameterValue(id::limiterStereoLink)->load(),100.f);
            expectEquals(b.apvts.getRawParameterValue(id::limiterLookahead)->load(),5.f);
            expect(b.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","output_gain","limiter"});
        }
        begin("Active limiter processBlock allocation tracking");
        if(!synthcat::test::trackingAvailable()){skip("allocation tracker unavailable");return;}
        {
            SynthCatProcessor p;
            set(p,id::limiterBypass,0.f);
            p.setRateAndBufferSizeDetails(48000,256);p.prepareToPlay(48000,256);
            juce::AudioBuffer<float> audio(2,256);
            long allocations=0;
            for(int i=0;i<16;++i)
            {
                fill(audio);
                set(p,id::limiterCeiling,-static_cast<float>(i));
                set(p,id::limiterRelease,5.f+100.f*i);set(p,id::limiterStereoLink,6.f*i);
                set(p,id::limiterLookahead,static_cast<float>(i));
                synthcat::test::ScopedAllocationCounter counter;
                p.processBlock(audio,midi);
                allocations+=counter.finish();
            }
            expectEquals(allocations,0L);
            p.releaseResources();
        }
    }
};
static LimiterProcessorTests limiterProcessorTests;
