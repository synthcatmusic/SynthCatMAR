#include "PluginProcessor.h"
#include "DSP/Dynamics/TransientShaperBlockCore.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"

namespace {
using namespace synthcat::dynamics;
namespace id=synthcat::params::id;
class TransientShaperProcessorTests final : public synthcat::test::SynthCatTest {
public:
    TransientShaperProcessorTests():SynthCatTest("Phase 7: registered transient shaper"){}
    void runTest() override {
        begin("Wet/dry endpoints and 20 ms mix ramp with warm detector");
        for(double fs:{44100.,48000.,96000.,192000.}){
            TransientShaperBlockCore block;TransientShaperCore ref;
            expect(block.prepare(fs,2,{12.,-6.},0.));ref.prepare(fs,{12.,-6.});
            const int ramp=static_cast<int>(std::round(fs*.020));
            bool exact=true;double maxError=0.;
            for(int i=0;i<3*ramp;++i){
                block.setMix(i<ramp||i>=2*ramp?0.:1.);
                const float l=signal(i),r=-l*.5f;
                const auto y=ref.process(l,r);
                const double w=i<ramp?0.:i<2*ramp?static_cast<double>(i-ramp+1)/ramp:1.-static_cast<double>(i-2*ramp+1)/ramp;
                float a=l,b=r;float* p[]{&a,&b};
                exact=exact&&block.process(p,2,1);
                const float el=blend(l,y.left,w),er=blend(r,y.right,w);
                maxError=std::max({maxError,std::abs(static_cast<double>(a)-el),std::abs(static_cast<double>(b)-er)});
                if(w==0.||w==1.)exact=exact&&a==el&&b==er;
            }
            expect(exact);expectWithinAbsoluteError(maxError,0.,2.e-6);
        }
        begin("Registered chain: default bypass, active wet/dry, mono/stereo and unchanged latency");
        for(int nc:{1,2})for(int mode:{0,1,2,3,4}){
            SynthCatProcessor p;auto layout=p.getBusesLayout();
            const auto channels=nc==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo();
            layout.inputBuses.set(0,channels);layout.outputBuses.set(0,channels);expect(p.setBusesLayout(layout));
            expect(p.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","output_gain","limiter"});
            expectEquals(raw(p,id::transientBypass),1.f);
            set(p,id::transientAttack,mode==3?0.f:12.f);set(p,id::transientSustain,mode==3?0.f:-6.f);
            set(p,id::transientMix,mode==1?37.f:mode==4?0.f:100.f);
            if(mode!=0)set(p,id::transientBypass,0.f);
            p.setRateAndBufferSizeDetails(48000.,257);p.prepareToPlay(48000.,257);
            constexpr int n=8192,latency=2376;expectEquals(p.getLatencySamples(),latency);
            juce::AudioBuffer<float> audio(nc,n);juce::MidiBuffer midi;
            for(int i=0;i<n;++i){audio.setSample(0,i,signal(i));if(nc==2)audio.setSample(1,i,-signal(i)*.5f);}
            p.processBlock(audio,midi);
            TransientShaperCore ref;ref.prepare(48000.,{raw(p,id::transientAttack),raw(p,id::transientSustain)});
            double error=0.;bool exactDry=true;
            const double w=mode==0?0.:raw(p,id::transientMix)/100.;
            for(int i=0;i<n;++i){
                const float dry=i<latency?0.f:signal(i-latency);
                const float dr=nc==1?dry:-dry*.5f;
                const auto y=ref.process(dry,dr);
                error=std::max(error,std::abs(static_cast<double>(audio.getSample(0,i))-blend(dry,y.left,w)));
                exactDry=exactDry&&audio.getSample(0,i)==dry;
                if(nc==2){error=std::max(error,std::abs(static_cast<double>(audio.getSample(1,i))-blend(dr,y.right,w)));exactDry=exactDry&&audio.getSample(1,i)==dr;}
            }
            expectWithinAbsoluteError(error,0.,2.e-6);
            expect(exactDry==(mode==0||mode==3||mode==4),"expected dry or shaped waveform");
            set(p,id::globalBypass,1.f);for(int ch=0;ch<nc;++ch)for(int i=0;i<n;++i)audio.setSample(ch,i,ch==0?.25f:-.125f);
            p.processBlock(audio,midi);expectEquals(audio.getSample(0,n-1),.25f);expectEquals(p.getLatencySamples(),latency);
            p.releaseResources();
        }
        begin("State round-trip and pre-transient state restores safe defaults");
        {
            SynthCatProcessor p;set(p,id::transientBypass,0.f);set(p,id::transientAttack,8.f);set(p,id::transientSustain,-5.f);set(p,id::transientMix,37.f);
            const juce::StringArray order{"input_gain","transient_shaper","compressor","saturation","output_gain","limiter"};
            expect(p.getChain().requestOrder(order));juce::MemoryBlock state;p.getStateInformation(state);
            SynthCatProcessor restored;restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
            expectEquals(raw(restored,id::transientBypass),0.f);
            expectWithinAbsoluteError(raw(restored,id::transientAttack),8.f,1.e-5f);
            expectWithinAbsoluteError(raw(restored,id::transientSustain),-5.f,1.e-5f);
            expectWithinAbsoluteError(raw(restored,id::transientMix),37.f,1.e-5f);
            expect(restored.getChain().getRequestedOrder()==order);
            juce::XmlElement old("SYNTHCAT_STATE");old.setAttribute("stateVersion",3);
            auto* comp=old.createNewChildElement("PARAM");comp->setAttribute("id",id::compressorThreshold);comp->setAttribute("value",-24.);
            old.createNewChildElement("CHAIN")->setAttribute("order","input_gain,compressor,saturation,output_gain,limiter");
            juce::AudioProcessor::copyXmlToBinary(old,state);restored.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
            expectEquals(raw(restored,id::transientBypass),1.f);expectEquals(raw(restored,id::transientAttack),0.f);expectEquals(raw(restored,id::transientSustain),0.f);expectEquals(raw(restored,id::transientMix),100.f);
            expectWithinAbsoluteError(raw(restored,id::compressorThreshold),-24.f,1.e-5f);
            expect(restored.getChain().getRequestedOrder()==juce::StringArray{"input_gain","compressor","saturation","transient_shaper","output_gain","limiter"});
        }
        begin("Transient telemetry reports coherent wet gain and lifecycle");
        {
            SynthCatProcessor p;TransientShaperTelemetry::Snapshot data;TransientShaperHistory::Snapshot history;
            expect(!p.readTransientTelemetry(data));expect(!p.readTransientHistory(history));
            set(p,id::transientAttack,12.f);set(p,id::transientSustain,-12.f);
            set(p,id::transientMix,0.f); // telemetry must stay wet-only despite dry mix and bypass
            p.setRateAndBufferSizeDetails(48000.,480);p.prepareToPlay(48000.,480);
            expect(!p.readTransientTelemetry(data));
            juce::AudioBuffer<float> audio(2,480);juce::MidiBuffer midi;
            bool positive=false,negative=false,coherent=true;
            std::uint32_t previous=0;
            for(int i=0;i<80;++i){
                for(int ch=0;ch<2;++ch)for(int j=0;j<480;++j)audio.setSample(ch,j,i%20<5?.5f:.015625f);
                p.processBlock(audio,midi);
                coherent=coherent&&p.readTransientTelemetry(data)&&data.sequence!=previous&&data.minimumDb<=data.maximumDb;
                positive=positive||data.maximumDb>1.f;negative=negative||data.minimumDb<-1.f;previous=data.sequence;
            }
            expect(coherent);expect(positive);expect(negative);
            expect(p.readTransientHistory(history)&&history.count==80);
            bool dryEqual=true,validHistory=true;
            for(unsigned k=0;k<history.count;++k){const auto& bin=history.bins[k];dryEqual=dryEqual&&bin[0]==bin[2]&&bin[1]==bin[3];validHistory=validHistory&&bin[0]<=bin[1]&&bin[4]<=bin[5];}
            expect(dryEqual);expect(validHistory);
            TransientShaperHistory::Snapshot incremental;
            expect(p.readTransientHistory(incremental,true)&&incremental.count==history.count&&incremental.end==history.end);
            bool equal=true;for(unsigned i=0;i<history.count;++i)equal=equal&&history.bins[i]==incremental.bins[i]&&history.bins[i][0]==history.bins[i][2]&&history.bins[i][1]==history.bins[i][3];
            expect(equal,"dry mix history retains input extrema");
            p.releaseResources();expect(!p.readTransientTelemetry(data));expectEquals(data.minimumDb,0.f);expect(!p.readTransientHistory(history)&&history.count==0);
            p.prepareToPlay(48000.,480);expect(!p.readTransientTelemetry(data));p.releaseResources();
        }
        begin("Active automation and local bypass under allocation tracking");
        if(!synthcat::test::trackingAvailable()){skip("allocation tracking unavailable");return;}
        SynthCatProcessor p;p.setRateAndBufferSizeDetails(48000.,257);p.prepareToPlay(48000.,257);
        juce::AudioBuffer<float> audio(2,257);juce::MidiBuffer midi;long allocations=0;bool finite=true;
        for(int i=0;i<80;++i){
            set(p,id::transientBypass,i%13==0?1.f:0.f);set(p,id::transientAttack,static_cast<float>(i%25-12));
            set(p,id::transientSustain,static_cast<float>(12-i%25));set(p,id::transientMix,static_cast<float>(i%51*2));
            for(int j=0;j<audio.getNumSamples();++j){audio.setSample(0,j,signal(i*257+j));audio.setSample(1,j,-.5f*signal(i*257+j));}
            synthcat::test::ScopedAllocationCounter counter;p.processBlock(audio,midi);allocations+=counter.finish();
            for(int ch=0;ch<2;++ch)for(int j=0;j<audio.getNumSamples();++j)finite=finite&&std::isfinite(audio.getSample(ch,j));
        }
        expect(finite);expectEquals(allocations,0L);expectEquals(p.getLatencySamples(),2376);p.releaseResources();
    }
private:
    static float raw(SynthCatProcessor& p,const char* key){return p.apvts.getRawParameterValue(key)->load();}
    static void set(SynthCatProcessor& p,const char* key,float value){auto* v=p.apvts.getParameter(key);v->setValueNotifyingHost(v->convertTo0to1(value));}
    static float signal(int i){return i%1024<256?.5f:i%1024<768?.0625f:0.f;}
    static float blend(float dry,float wet,double w){return static_cast<float>(static_cast<double>(dry)+(static_cast<double>(wet)-dry)*w);}
};
static TransientShaperProcessorTests transientShaperProcessorTests;
}
