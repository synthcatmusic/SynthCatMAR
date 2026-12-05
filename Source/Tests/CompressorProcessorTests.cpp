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
            set(p,id::compressorAutoRelease,1.f);set(p,id::compressorLookahead,7.5f);set(p,id::compressorStyle,4.f);
            expect(p.getChain().requestOrder({"input_gain","compressor","saturation","transient_shaper","output_gain","limiter"}));
            juce::MemoryBlock state;p.getStateInformation(state);
            SynthCatProcessor restored;restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
            expectEquals(raw(restored,id::compressorBypass),0.f);
            expectWithinAbsoluteError(raw(restored,id::compressorThreshold),-32.f,1e-5f);
            expectEquals(raw(restored,id::compressorDetector),1.f);
            expectWithinAbsoluteError(raw(restored,id::compressorMix),37.f,1e-5f);
            expectEquals(raw(restored,id::compressorScHpEnabled),1.f);expectWithinAbsoluteError(raw(restored,id::compressorScHpHz),123.f,.01f);
            expectEquals(raw(restored,id::compressorScLpEnabled),1.f);expectWithinAbsoluteError(raw(restored,id::compressorScLpHz),8000.f,.01f);
            expectEquals(raw(restored,id::compressorAutoRelease),1.f);
            expectWithinAbsoluteError(raw(restored,id::compressorLookahead),7.5f,.001f);
            expectEquals(raw(restored,id::compressorStyle),4.f);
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
            expectEquals(raw(restored,id::compressorAutoRelease),0.f);
            expectEquals(raw(restored,id::compressorLookahead),0.f);
            expectEquals(raw(restored,id::compressorStyle),0.f);
            expectWithinAbsoluteError(raw(restored,id::inputGain),3.f,1e-5f);
            expect(restored.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","output_gain","limiter"});
        }
        begin ("Lookahead prepare-only policy, aligned dry paths and stable host PDC");
        for(int nc:{1,2}){
            auto proc=std::make_unique<SynthCatProcessor>();
            auto& p=*proc;
            auto layout=p.getBusesLayout();
            layout.inputBuses.set(0,nc==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());
            layout.outputBuses.set(0,layout.inputBuses[0]);
            expect(p.setBusesLayout(layout));
            auto* lookahead=p.apvts.getParameter(id::compressorLookahead);
            expect(lookahead&&!lookahead->isAutomatable());
            expect(!p.compressorLookaheadStatus().available());
            set(p,id::compressorLookahead,10.f);set(p,id::compressorMix,0.f);
            p.setRateAndBufferSizeDetails(48000.,257);p.prepareToPlay(48000.,257);
            constexpr int extra=480,total=latency+extra;
            expectEquals(p.getLatencySamples(),total);
            auto applied=p.compressorLookaheadStatus();
            expect(applied.available()&&!applied.pending(10.));expectEquals(applied.samples,extra);
            const auto value=[](int t){return t<0?0.f:float(t%127+1)/256.f;};
            int clock=0,errors=0;
            const auto render=[&](int count){
                juce::AudioBuffer<float> b(nc,count);
                for(int i=0;i<count;++i){b.setSample(0,i,value(clock+i));if(nc==2)b.setSample(1,i,-value(clock+i));}
                p.processBlock(b,midi);
                for(int i=0;i<count;++i){
                    const float expected=value(clock+i-total);
                    // Equal-signal crossfades may round by one float ULP.
                    if(std::abs(b.getSample(0,i)-expected)>1.e-7f)++errors;
                    if(nc==2&&std::abs(b.getSample(1,i)+expected)>1.e-7f)++errors;
                }
                clock+=count;
            };
            render(5003);
            set(p,id::compressorBypass,0.f);render(5003);
            set(p,id::globalBypass,1.f);render(5003);
            set(p,id::compressorLookahead,20.f);render(5003);
            expectEquals(p.getLatencySamples(),total);
            applied=p.compressorLookaheadStatus();expectEquals(applied.samples,extra);expect(applied.pending(20.));
            expect(p.getChain().requestOrder({"input_gain","compressor","saturation","transient_shaper","output_gain","limiter"}));
            render(10000);expect(!p.getChain().isTransitioning());
            expectEquals(p.getLatencySamples(),total);
            set(p,id::globalBypass,0.f);render(10000);
            expectEquals(errors,0);
            p.releaseResources();expect(!p.compressorLookaheadStatus().available());
            p.prepareToPlay(48000.,257);
            expectEquals(p.getLatencySamples(),latency+960);
            applied=p.compressorLookaheadStatus();expectEquals(applied.samples,960);expect(!applied.pending(20.));
            set(p,id::compressorLookahead,0.f);
            expectEquals(p.getLatencySamples(),latency+960);
            p.releaseResources();p.prepareToPlay(48000.,257);
            expectEquals(p.getLatencySamples(),latency);expectEquals(p.compressorLookaheadStatus().samples,0);
            p.releaseResources();
        }
        begin ("Host Style choice drives actual steady-state compressor attenuation");
        {
            auto p=std::make_unique<SynthCatProcessor>();
            auto* style=dynamic_cast<juce::AudioParameterChoice*>(p->apvts.getParameter(id::compressorStyle));
            expect(style&&style->isAutomatable());
            if(style){
                expectEquals(style->choices.size(),5);
                for(int i=0;i<style->choices.size()&&i<5;++i)
                    expectEquals(style->choices[i],juce::String(synthcat::dynamics::compressorStyleNames[std::size_t(i)]));
            }
            set(*p,id::compressorBypass,0);set(*p,id::compressorThreshold,-24);set(*p,id::compressorRatio,4);
            set(*p,id::compressorKnee,0);set(*p,id::compressorAttack,1);set(*p,id::compressorRelease,10);
            p->prepareToPlay(48000.,480);juce::AudioBuffer<float> audio(2,480);
            const double a=.75*(20.*std::log10(.5)+24.);
            for(int i:{0,1,2,3,4,0}){
                set(*p,id::compressorStyle,float(i));
                for(int j=0;j<100;++j){fill(audio);p->processBlock(audio,midi);}
                const double gr=i==2?a*(a+3.)/(a+6.):i==4?a*a/(a+8.):a;
                synthcat::dynamics::CompressorTelemetry::Snapshot state;
                expect(p->readCompressorTelemetry(state));
                expectWithinAbsoluteError(state.leftDb,float(gr),.011f);
                expectEquals(state.leftDb,state.rightDb);
                expectWithinAbsoluteError(audio.getSample(0,479),float(.5*std::pow(10.,-gr/20.)),2.e-6f);
                expectEquals(p->getLatencySamples(),latency);
            }
            p->releaseResources();
        }
        begin ("Auto Release changes sustained recovery, not attack, latency or dry path");
        {
            auto manual=std::make_unique<SynthCatProcessor>(),automatic=std::make_unique<SynthCatProcessor>();
            for(auto* q:{manual.get(),automatic.get()}){
                set(*q,id::compressorBypass,0.f);set(*q,id::compressorThreshold,-36.f);
                set(*q,id::compressorRatio,4.f);set(*q,id::compressorKnee,0.f);
                set(*q,id::compressorAttack,1.f);set(*q,id::compressorRelease,100.f);
                set(*q,id::compressorAutoRelease,q==automatic.get()?1.f:0.f);
                q->prepareToPlay(48000.,480);
            }
            juce::AudioBuffer<float> a(2,480),b(2,480);juce::MidiBuffer midi;
            const auto render=[&](float level,int blocks){
                for(int j=0;j<blocks;++j){
                    for(int ch=0;ch<2;++ch)juce::FloatVectorOperations::fill(a.getWritePointer(ch),level,480);
                    b.makeCopyOf(a);manual->processBlock(a,midi);automatic->processBlock(b,midi);
                }
            };
            synthcat::dynamics::CompressorTelemetry::Snapshot x,y;
            render(.5f,60);expect(manual->readCompressorTelemetry(x)&&automatic->readCompressorTelemetry(y));
            expectWithinAbsoluteError(x.leftDb,y.leftDb,.02f);
            render(.001f,5);expect(manual->readCompressorTelemetry(x)&&automatic->readCompressorTelemetry(y));
            expect(y.leftDb>x.leftDb+1.f);expectEquals(y.leftDb,y.rightDb);
            expectEquals(manual->getLatencySamples(),automatic->getLatencySamples());
            expectEquals(automatic->getLatencySamples(),latency);
            set(*manual,id::compressorMix,0);set(*automatic,id::compressorMix,0);
            render(.125f,20);
            expectWithinAbsoluteError(a.getSample(0,479),.125f,1.e-6f);
            expectWithinAbsoluteError(b.getSample(0,479),.125f,1.e-6f);
            manual->releaseResources();automatic->releaseResources();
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
            set(p,id::compressorLookahead,10.f);
            p.setRateAndBufferSizeDetails(48000,257);p.prepareToPlay(48000,257);
            juce::AudioBuffer<float> b(nc,257);
            long allocations=0;bool finite=true;
            for(int block=0;block<40;++block)
            {
                set(p,id::compressorThreshold,-10.f-static_cast<float>(block));
                set(p,id::compressorDetector,static_cast<float>(block%2));
                set(p,id::compressorAutoRelease,static_cast<float>((block/3)%2));
                set(p,id::compressorLookahead,static_cast<float>(block%21));
                set(p,id::compressorStyle,static_cast<float>(block%5));
                set(p,id::compressorMix,static_cast<float>(block*2));
                set(p,id::compressorStereoLink,100.f-static_cast<float>(block));
                fill(b);
                synthcat::test::ScopedAllocationCounter counter;
                p.processBlock(b,midi);
                allocations+=counter.finish();
                for(int ch=0;ch<nc;++ch)for(int i=0;i<b.getNumSamples();++i)
                    finite=finite&&std::isfinite(b.getSample(ch,i));
            }
            expect(finite);expectEquals(allocations,0L);expectEquals(p.getLatencySamples(),latency+480);
            p.releaseResources();
        }
    }
};
static CompressorProcessorTests compressorProcessorTests;
