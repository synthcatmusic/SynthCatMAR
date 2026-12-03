#include "PluginProcessor.h"
#include "DSP/Dynamics/ThreeBandRoutingCore.h"
#include "DSP/Dynamics/ThreeBandModule.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"

namespace {
using Mode=SynthCatProcessor::ExperimentalMultiband;
using Core=synthcat::dynamics::ThreeBandRoutingCore;
using namespace synthcat::dynamics;
namespace id=synthcat::params::id;
float raw(SynthCatProcessor& p,const char* key){return p.apvts.getRawParameterValue(key)->load();}
void set(SynthCatProcessor& p,const char* key,float value){auto* v=p.apvts.getParameter(key);v->setValueNotifyingHost(v->convertTo0to1(value));}
float sample(int i,int ch) {return static_cast<float>(.4*std::sin(.025*i)+.2*std::cos(.6*i))*(ch==0?1.f:-.5f);}
void prepare(SynthCatProcessor& p,double fs,int nc) {
    auto l=p.getBusesLayout();auto c=nc==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo();
    l.inputBuses.set(0,c);l.outputBuses.set(0,c);p.setBusesLayout(l);p.setRateAndBufferSizeDetails(fs,257);p.prepareToPlay(fs,257);
}
class ThreeBandProcessorTests final:public synthcat::test::SynthCatTest {
public:
    ThreeBandProcessorTests():SynthCatTest("Phase 7: experimental multiband processor"){}
    void runTest() override {
        begin("Configured distribution factory and safe defaults");
        {
            std::unique_ptr<juce::AudioProcessor> factory(createPluginFilter());
            auto* p=dynamic_cast<SynthCatProcessor*>(factory.get());
            expect(p!=nullptr);
            if (p!=nullptr)
            {
                constexpr int mode=SYNTHCAT_EXPECTED_FACTORY_MODE;
                constexpr int eqCount=SYNTHCAT_EXPECTED_EQ_COUNT;
                expectEquals(p->getParameters().size(),(mode==3?78:mode==2?74:mode==1?76:36)+eqCount);
                expect((p->getChain().findModule("eq")>=0)==(eqCount>0));
                expect((p->apvts.getParameter("eq_latency_budget")!=nullptr)==(eqCount==824));
                if(eqCount>0)expectEquals(raw(*p,"eq_bypass"),1.f);
                expect((p->getChain().findModule("multiband")>=0)==(mode!=0));
                if(mode!=0)expectEquals(raw(*p,id::multibandBypass),1.f);
                if(mode==3)
                {
                    expectEquals(raw(*p,id::multibandPhase),0.f);
                    expectEquals(raw(*p,id::multibandLatencyPolicy),0.f);
                }
            }
        }
        begin("Default registration unchanged; opt-in order and legacy repair");
        auto normalOwner=std::make_unique<SynthCatProcessor>();auto& normal=*normalOwner;expectEquals(normal.getChain().findModule("multiband"),-1);
        auto experimentalOwner=std::make_unique<SynthCatProcessor>(Mode::minimumPhase);auto& experimental=*experimentalOwner;
        expect(experimental.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","multiband","output_gain","limiter"});
        expectEquals(normal.getParameters().size(),36);
        expectEquals(experimental.getParameters().size(),76);
        auto firOwner=std::make_unique<SynthCatProcessor>(Mode::linearPhase);auto& fir=*firOwner;expectEquals(fir.getParameters().size(),74);
        expect(normal.apvts.getParameter(id::multibandBypass)==nullptr);
        expect(fir.apvts.getParameter(id::multibandLowCut)==nullptr&&fir.apvts.getParameter(id::multibandHighCut)==nullptr);
        expectEquals(raw(experimental,id::multibandBypass),1.f);
        juce::MemoryBlock state;normal.getStateInformation(state);experimental.setStateInformation(state.getData(),static_cast<int>(state.getSize()));
        expect(experimental.getChain().getRequestedOrder()==juce::StringArray{"input_gain","saturation","compressor","transient_shaper","multiband","output_gain","limiter"});
        begin("Corrupt state: malformed parameters default, finite values clamp, duplicates first wins");
        {
            auto pOwner=std::make_unique<SynthCatProcessor>(Mode::selectable);auto& p=*pOwner;
            set(p,id::multibandBypass,0);set(p,id::multibandMix,42);
            auto load=[&](const juce::String& content){
                auto xml=juce::parseXML("<SYNTHCAT_STATE stateVersion=\"3\">"+content+"</SYNTHCAT_STATE>");
                juce::MemoryBlock blob;juce::AudioProcessor::copyXmlToBinary(*xml,blob);
                p.setStateInformation(blob.getData(),static_cast<int>(blob.getSize()));
            };
            auto node=[](const char* key,const char* value){return juce::String("<PARAM id=\"")+key+"\" value=\""+value+"\"/>";};
            load(node(id::multibandBypass,"garbage")+node(id::multibandMix,"NaN")
                +node(id::multibandPhase,"1junk")+node(id::multibandLatencyPolicy,"1e9999")
                +node(id::multibandLowCut,"1e3")+node(id::multibandHighCut,"-999")
                +node(id::multibandBand[0][id::ratio],"3.25")+node(id::multibandBand[0][id::ratio],"40")
                +"<OTHER id=\"multiband_bypass\" value=\"0\"/>");
            expectEquals(raw(p,id::multibandBypass),1.f);
            expectEquals(raw(p,id::multibandMix),100.f);
            expectEquals(raw(p,id::multibandPhase),0.f);
            expectEquals(raw(p,id::multibandLatencyPolicy),0.f);
            expectEquals(raw(p,id::multibandLowCut),800.f);
            expectEquals(raw(p,id::multibandHighCut),1500.f);
            expectWithinAbsoluteError(raw(p,id::multibandBand[0][id::ratio]),3.25f,1.e-5f);
            int matching=0;for(auto child:p.apvts.copyState())if(child.getProperty("id").toString()==id::multibandBypass)++matching;
            expectEquals(matching,1);
            load(node(id::multibandBypass,"0")+node(id::multibandMix,"7.5e1")+node(id::multibandPhase,"1"));
            expectEquals(raw(p,id::multibandBypass),0.f);expectEquals(raw(p,id::multibandMix),75.f);expectEquals(raw(p,id::multibandPhase),1.f);
            prepare(p,48000.,2);expectEquals(p.activeMultibandPhase(),1);p.releaseResources();
        }
        begin("Both modes: latency, default raw bypass, active reference and global bypass");
        for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2})for(auto mode:{Mode::minimumPhase,Mode::linearPhase}) {
            auto pOwner=std::make_unique<SynthCatProcessor>(mode);auto& p=*pOwner;auto activeOwner=std::make_unique<SynthCatProcessor>(mode);auto& active=*activeOwner;
            set(active,id::multibandBypass,0.f);
            prepare(p,fs,nc);prepare(active,fs,nc);
            const int base=1416+static_cast<int>(std::llround(fs*.020));
            const int added=mode==Mode::linearPhase?static_cast<int>(std::llround(fs*.020))+256:0;
            const int latency=base+added,n=latency+8192;
            expectEquals(p.getLatencySamples(),latency);expectEquals(active.getLatencySamples(),latency);
            std::array<ThreeBandSettings,3> settings{};for(auto& b:settings)b.dynamics.ratio=2.;
            Core ref;expect(ref.prepare(fs,nc,mode==Mode::linearPhase?Core::Mode::linearPhase:Core::Mode::minimumPhase,180.,2500.,256,settings));
            juce::AudioBuffer<float> dry(nc,n),wet(nc,n);juce::MidiBuffer midi;
            for(int ch=0;ch<nc;++ch)for(int i=0;i<n;++i){dry.setSample(ch,i,sample(i,ch));wet.setSample(ch,i,sample(i,ch));}
            p.processBlock(dry,midi);active.processBlock(wet,midi);
            bool exact=true;double err=0.,difference=0.;
            for(int i=0;i<n;++i){const auto r=ref.process(i<base?0.f:sample(i-base,0),i<base?0.f:sample(i-base,nc==1?0:1));
                for(int ch=0;ch<nc;++ch){const float d=i<latency?0.f:sample(i-latency,ch);exact=exact&&dry.getSample(ch,i)==d;err=std::max(err,std::abs(double(wet.getSample(ch,i))-(ch==0?r.left:r.right)));difference=std::max(difference,std::abs(double(wet.getSample(ch,i))-d));}}
            expect(exact,"default bypass exact");expectWithinAbsoluteError(err,0.,2.e-6);expect(difference>.01);
            set(active,id::multibandBypass,1.f);
            auto* bypass=active.getBypassParameter();bypass->setValueNotifyingHost(1.f);
            for(int ch=0;ch<nc;++ch)for(int i=0;i<n;++i)wet.setSample(ch,i,ch==0?.25f:-.125f);
            active.processBlock(wet,midi);expectEquals(wet.getSample(0,n-1),.25f);if(nc==2)expectEquals(wet.getSample(1,n-1),-.125f);expectEquals(active.getLatencySamples(),latency);
            p.releaseResources();active.releaseResources();
        }
        begin("Every experimental parameter round-trips; legacy project restores defaults");
        for(auto mode:{Mode::minimumPhase,Mode::linearPhase}) {
            auto sourceOwner=std::make_unique<SynthCatProcessor>(mode);auto& source=*sourceOwner;auto destOwner=std::make_unique<SynthCatProcessor>(mode);auto& dest=*destOwner;std::vector<std::pair<juce::String,float>> values;
            for(auto* param:source.getParameters())if(auto* p=dynamic_cast<juce::RangedAudioParameter*>(param))if(p->paramID.startsWith("multiband_")){
                const bool sourceId=std::any_of(id::multibandDetectorSource.begin(),id::multibandDetectorSource.end(),[&](const char* key){return p->paramID==key;});
                expectEquals(p->getVersionHint(),sourceId?8:7);expect(p->isAutomatable());
                p->setValueNotifyingHost(p->getDefaultValue()>.5f?.17f:.83f);
                values.emplace_back(p->paramID,source.apvts.getRawParameterValue(p->paramID)->load());
            }
            expectEquals(static_cast<int>(values.size()),mode==Mode::minimumPhase?40:38);
            expectEquals(raw(source,id::multibandBypass),0.f);
            juce::MemoryBlock saved;source.getStateInformation(saved);
            dest.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            for(const auto& v:values)expectWithinAbsoluteError(dest.apvts.getRawParameterValue(v.first)->load(),v.second,1.e-4f);
            normal.getStateInformation(saved);dest.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            for(const auto& v:values){auto* param=dest.apvts.getParameter(v.first);expectWithinAbsoluteError(dest.apvts.getRawParameterValue(v.first)->load(),param->convertFrom0to1(param->getDefaultValue()),1.e-4f);}
            expectEquals(raw(dest,id::multibandBypass),1.f);
        }
        begin("Phase 8: native multiband sidechain bus drives programme only");
        for(auto mode:{Mode::minimumPhase,Mode::linearPhase,Mode::selectable}){
            auto owner=std::make_unique<SynthCatProcessor>(mode);auto& p=*owner;
            auto layout=p.getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());
            expect(p.setBusesLayout(layout));
            set(p,id::multibandBypass,0.f);set(p,id::multibandBand[0][id::solo],1.f);
            set(p,id::multibandBand[0][id::threshold],-24.f);set(p,id::multibandBand[0][id::ratio],4.f);
            set(p,id::multibandBand[0][id::knee],0.f);set(p,id::multibandBand[0][id::attack],1.f);set(p,id::multibandBand[0][id::release],30.f);
            if(mode==Mode::selectable){set(p,id::multibandPhase,1.f);set(p,id::multibandLatencyPolicy,1.f);}
            set(p,id::multibandDetectorSource[0],2.f);
            prepare(p,48000.,2);const int latency=p.getLatencySamples();
            juce::AudioBuffer<float> buffer(4,4096);juce::MidiBuffer midi;int position=0;
            bool intact=true,finite=true;
            const auto render=[&](float main,float key){double energy=0.;
                for(int block=0;block<8;++block){
                    for(int i=0;i<4096;++i){const float tone=static_cast<float>(std::sin(6.283185307179586*70.*position++/48000.));
                        buffer.setSample(0,i,main*tone);buffer.setSample(1,i,main*tone);buffer.setSample(2,i,key*tone);buffer.setSample(3,i,key*tone);}
                    const auto first=position-4096;p.processBlock(buffer,midi);
                    for(int i=0;i<4096;++i){const float expected=key*static_cast<float>(std::sin(6.283185307179586*70.*(first+i)/48000.));
                        intact=intact&&buffer.getSample(2,i)==expected&&buffer.getSample(3,i)==expected;
                        const float l=buffer.getSample(0,i),r=buffer.getSample(1,i);finite=finite&&std::isfinite(l)&&std::isfinite(r);
                        if(block==7)energy+=double(l)*l+double(r)*r;}
                }return energy;};
            const double reduced=render(.02f,.8f);
            set(p,id::multibandDetectorSource[0],0.f);const double internal=render(.02f,.8f);
            expect(internal>0.);expect(reduced<internal*.2);
            set(p,id::multibandDetectorSource[0],2.f);const double silence=render(0.f,.8f);
            expectWithinAbsoluteError(silence,0.,1.e-12);expect(intact&&finite);expectEquals(p.getLatencySamples(),latency);p.releaseResources();
        }
        begin("Compressor ratios retain numeric identity and use ratio notation");
        {
            auto owner=std::make_unique<SynthCatProcessor>(Mode::selectable);auto& p=*owner;
            std::array<const char*,4> keys{id::compressorRatio,id::multibandBand[0][id::ratio],id::multibandBand[1][id::ratio],id::multibandBand[2][id::ratio]};
            for(const auto* key:keys){auto* parameter=p.apvts.getParameter(key);expect(parameter!=nullptr);if(!parameter)continue;
                expect(parameter->getLabel()==":1");
                expectWithinAbsoluteError(parameter->convertFrom0to1(parameter->getDefaultValue()),2.f,.001f);
                expectWithinAbsoluteError(parameter->convertFrom0to1(0.f),1.f,.001f);
                expectWithinAbsoluteError(parameter->convertFrom0to1(1.f),40.f,.001f);
                for(const auto& v:std::array<std::pair<float,const char*>,5>{{{1.f,"1:1"},{2.f,"2:1"},{4.25f,"4.25:1"},{8.f,"8:1"},{40.f,"40:1"}}}){
                    const float n=parameter->convertTo0to1(v.first);
                    expect(parameter->getText(n,32)==v.second);
                    expectWithinAbsoluteError(parameter->convertFrom0to1(parameter->getValueForText(v.second)),v.first,.001f);
                    expectWithinAbsoluteError(parameter->convertFrom0to1(parameter->getValueForText(juce::String(v.first,2))),v.first,.001f);
                }
            }
        }
        begin("Nondefault APVTS values reach routing core in both modes");
        for(auto mode:{Mode::minimumPhase,Mode::linearPhase}) {
            auto pOwner=std::make_unique<SynthCatProcessor>(mode);auto& p=*pOwner;set(p,id::multibandBypass,0);set(p,id::multibandMix,67);
            std::array<ThreeBandSettings,3> settings{};ThreeBandMixSettings mix;mix.mix=raw(p,id::multibandMix)/100.;
            for(std::size_t k=0;k<3;++k){const auto& b=id::multibandBand[k];const float f=static_cast<float>(k);
                set(p,b[id::threshold],-25.f-f*5);set(p,b[id::ratio],3.f+f);set(p,b[id::knee],4.f+f*2);set(p,b[id::attack],2.f+f);set(p,b[id::release],80.f+f*25);
                set(p,b[id::makeup],-2.f+f*2);set(p,b[id::mix],40.f+f*20);set(p,b[id::stereoLink],20.f+f*30);set(p,b[id::detector],k==1?1.f:0.f);set(p,b[id::solo],k!=2?1.f:0.f);set(p,b[id::mute],k==1?1.f:0.f);
                settings[k]={{raw(p,b[id::threshold]),raw(p,b[id::ratio]),raw(p,b[id::knee]),raw(p,b[id::attack]),raw(p,b[id::release])},raw(p,b[id::detector])>=.5f?DetectorMode::RMS:DetectorMode::Peak,raw(p,b[id::stereoLink])/100.};
                mix.bands[k]={raw(p,b[id::makeup]),raw(p,b[id::mix])/100.,raw(p,b[id::solo])>=.5f,raw(p,b[id::mute])>=.5f};
            }
            double low=180,high=2500;if(mode==Mode::minimumPhase){set(p,id::multibandLowCut,375);set(p,id::multibandHighCut,4200);low=raw(p,id::multibandLowCut);high=raw(p,id::multibandHighCut);}
            prepare(p,48000.,2);Core ref;expect(ref.prepare(48000.,2,mode==Mode::minimumPhase?Core::Mode::minimumPhase:Core::Mode::linearPhase,low,high,256,settings,mix));
            constexpr int n=8192,base=2376;juce::AudioBuffer<float> audio(2,n);juce::MidiBuffer midi;
            for(int i=0;i<n;++i)for(int ch=0;ch<2;++ch)audio.setSample(ch,i,sample(i,ch));
            p.processBlock(audio,midi);
            double error=0.;for(int i=0;i<n;++i){const auto expected=ref.process(i<base?0.f:sample(i-base,0),i<base?0.f:sample(i-base,1));error=std::max({error,std::abs(double(audio.getSample(0,i))-expected.left),std::abs(double(audio.getSample(1,i))-expected.right)});}
            expectWithinAbsoluteError(error,0.,2.e-6);p.releaseResources();
        }
        begin("Live APVTS automation reaches the DSP at chunk boundaries, including retarget and reset");
        for(auto mode:{Mode::minimumPhase,Mode::linearPhase})for(int nc:{1,2}) {
            auto pOwner=std::make_unique<SynthCatProcessor>(mode);auto& p=*pOwner;
            using Module=synthcat::dsp::ThreeBandModule;
            const auto coreMode=mode==Mode::minimumPhase?Core::Mode::minimumPhase:Core::Mode::linearPhase;
            Module module(coreMode,p.apvts);module.prepare(48000.,2048,nc);
            std::array<ThreeBandSettings,3> settings{};for(auto& b:settings)b.dynamics.ratio=2.;
            Core ref;expect(ref.prepare(48000.,nc,coreMode,180.,2500.,256,settings));
            ThreeBandMixSettings mix;juce::AudioBuffer<float> audio(nc,2048);double error=0.;int pos=0;
            for(int event=0;event<72;++event){
                set(p,id::multibandMix,float(event%11*10));mix.mix=raw(p,id::multibandMix)/100.;
                for(std::size_t k=0;k<3;++k){const auto& b=id::multibandBand[k];const int v=event+static_cast<int>(k)*3;
                    set(p,b[id::threshold],-float(v%61));set(p,b[id::ratio],1.f+float(v%20));set(p,b[id::knee],float(v%25));
                    set(p,b[id::attack],.1f+float(v%20));set(p,b[id::release],float(1+v*7));set(p,b[id::makeup],float(v%25-12));
                    set(p,b[id::mix],float(v%11*10));set(p,b[id::stereoLink],float(v%11*10));set(p,b[id::detector],float(v%2));
                    set(p,b[id::solo],event%7==0&&k==1?1.f:0.f);set(p,b[id::mute],v%9==0?1.f:0.f);
                    settings[k]={{raw(p,b[id::threshold]),raw(p,b[id::ratio]),raw(p,b[id::knee]),raw(p,b[id::attack]),raw(p,b[id::release])},raw(p,b[id::detector])>=.5f?DetectorMode::RMS:DetectorMode::Peak,raw(p,b[id::stereoLink])/100.};
                    mix.bands[k]={raw(p,b[id::makeup]),raw(p,b[id::mix])/100.,raw(p,b[id::solo])>=.5f,raw(p,b[id::mute])>=.5f};
                }
                ref.setDynamicsTargets(settings);ref.setMixTargets(mix);
                if(mode==Mode::minimumPhase){set(p,id::multibandLowCut,float(150+event%14*50));set(p,id::multibandHighCut,float(1500+event%14*500));expect(ref.setIIRCutoffs(raw(p,id::multibandLowCut),raw(p,id::multibandHighCut)));}
                if(event==21||event==43){module.reset();ref.reset();}
                const int n=event%3==0?17:event%3==1?257:2048;
                for(int ch=0;ch<nc;++ch)for(int j=0;j<n;++j)audio.setSample(ch,j,sample(pos+j,ch));
                module.process(audio.getArrayOfWritePointers(),nc,n);
                for(int j=0;j<n;++j){const auto y=ref.process(sample(pos+j,0),sample(pos+j,nc==1?0:1));error=std::max(error,std::abs(double(audio.getSample(0,j))-y.left));if(nc==2)error=std::max(error,std::abs(double(audio.getSample(1,j))-y.right));}
                pos+=n;
            }
            expectWithinAbsoluteError(error,0.,2.e-6);expectEquals(module.getLatencySamples(),static_cast<int>(ref.latencySamples()));
        }
        begin("Selectable phase latches only at prepare, preserves latency and audio during pending requests");
        for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2}){
            auto pOwner=std::make_unique<SynthCatProcessor>(Mode::selectable);auto& p=*pOwner;auto fixedIIROwner=std::make_unique<SynthCatProcessor>(Mode::minimumPhase);auto& fixedIIR=*fixedIIROwner;auto fixedFIROwner=std::make_unique<SynthCatProcessor>(Mode::linearPhase);auto& fixedFIR=*fixedFIROwner;
            expectEquals(p.getParameters().size(),78);
            auto* phase=p.apvts.getParameter(id::multibandPhase);expect(phase&&!phase->isAutomatable());
            expectEquals(p.activeMultibandPhase(),-1);expectEquals(raw(p,id::multibandPhase),0.f);
            for(auto* q:{&p,&fixedIIR,&fixedFIR}){set(*q,id::multibandBypass,0);prepare(*q,fs,nc);}
            set(p,id::multibandLowCut,420);set(p,id::multibandHighCut,3900);
            set(fixedIIR,id::multibandLowCut,420);set(fixedIIR,id::multibandHighCut,3900);
            const int iirLatency=fixedIIR.getLatencySamples(),firLatency=fixedFIR.getLatencySamples();
            expectEquals(p.getLatencySamples(),iirLatency);expectEquals(p.activeMultibandPhase(),0);
            set(p,id::multibandPhase,1);
            juce::AudioBuffer<float> a(nc,257),b(nc,257);juce::MidiBuffer midi;
            auto compare=[&](SynthCatProcessor& ref,int desired,int latency){bool exact=true;long allocations=0;
                for(int block=0;block<40;++block){for(int c=0;c<nc;++c)for(int j=0;j<257;++j){const auto v=sample(block*257+j,c);a.setSample(c,j,v);b.setSample(c,j,v);}
                    synthcat::test::ScopedAllocationCounter counter;p.processBlock(a,midi);allocations+=counter.finish();ref.processBlock(b,midi);
                    for(int c=0;c<nc;++c)for(int j=0;j<257;++j)exact=exact&&a.getSample(c,j)==b.getSample(c,j);
                }
                expect(exact);if(synthcat::test::trackingAvailable())expectEquals(allocations,0L);
                expectEquals(p.activeMultibandPhase(),desired);expectEquals(p.getLatencySamples(),latency);
                const auto display=p.getLatencyDisplay();expectEquals(display.samples,latency);expectWithinAbsoluteError(display.milliseconds,1000.*latency/fs,.005001);
            };
            compare(fixedIIR,0,iirLatency);
            juce::MemoryBlock saved;p.getStateInformation(saved);auto restoredOwner=std::make_unique<SynthCatProcessor>(Mode::selectable);auto& restored=*restoredOwner;restored.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            expectEquals(raw(restored,id::multibandPhase),1.f);expectEquals(restored.activeMultibandPhase(),-1);
            prepare(restored,fs,nc);expectEquals(restored.activeMultibandPhase(),1);expectEquals(restored.getLatencySamples(),firLatency);restored.releaseResources();
            p.releaseResources();expectEquals(p.activeMultibandPhase(),-1);prepare(p,fs,nc);
            expectEquals(p.activeMultibandPhase(),1);expectEquals(p.getLatencySamples(),firLatency);
            // Pending IIR and stored nondefault IIR cuts must not affect the fixed FIR path.
            set(p,id::multibandPhase,0);compare(fixedFIR,1,firLatency);
            p.releaseResources();fixedIIR.releaseResources();prepare(p,fs,nc);prepare(fixedIIR,fs,nc);
            compare(fixedIIR,0,iirLatency);
            p.releaseResources();fixedIIR.releaseResources();fixedFIR.releaseResources();
            normal.getStateInformation(saved);p.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            expectEquals(raw(p,id::multibandPhase),0.f);expectEquals(raw(p,id::multibandBypass),1.f);
        }
        begin("Live phase policy: stable PDC, reversals, exact dry bypass and persisted selection");
        for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2}){
            auto pOwner=std::make_unique<SynthCatProcessor>(Mode::selectable);auto& p=*pOwner;auto* policy=p.apvts.getParameter(id::multibandLatencyPolicy);
            expect(policy&&!policy->isAutomatable());expectEquals(raw(p,id::multibandLatencyPolicy),0.f);
            set(p,id::multibandLatencyPolicy,1);prepare(p,fs,nc);
            const int latency=1416+2*static_cast<int>(std::llround(fs*.020))+256;
            const int transition=static_cast<int>(std::llround(fs*.005));
            expectEquals(p.getLatencySamples(),latency);expectEquals(p.activeMultibandLatencyPolicy(),1);expectEquals(p.activeMultibandPhase(),0);
            juce::AudioBuffer<float> data(nc,4096);juce::MidiBuffer midi;int pos=0;long allocations=0;bool exact=true,finite=true;
            auto process=[&](int n,bool verifyDry){
                juce::AudioBuffer<float> view(data.getArrayOfWritePointers(),nc,n);
                for(int ch=0;ch<nc;++ch)for(int j=0;j<n;++j)view.setSample(ch,j,sample(pos+j,ch));
                synthcat::test::ScopedAllocationCounter counter;p.processBlock(view,midi);allocations+=counter.finish();
                for(int ch=0;ch<nc;++ch)for(int j=0;j<n;++j){const auto v=view.getSample(ch,j);finite=finite&&std::isfinite(v);if(verifyDry)exact=exact&&v==(pos+j<latency?0.f:sample(pos+j-latency,ch));}
                pos+=n;expectEquals(p.getLatencySamples(),latency);expectEquals(p.getLatencyDisplay().samples,latency);
            };
            process(17,true);set(p,id::multibandPhase,1);process(1,true);expectEquals(p.activeMultibandPhase(),2);
            process(transition-1,true);expectEquals(p.activeMultibandPhase(),1);
            set(p,id::multibandPhase,0);process(17,true);expectEquals(p.activeMultibandPhase(),2);
            set(p,id::multibandPhase,1);process(transition,true);expectEquals(p.activeMultibandPhase(),1);
            set(p,id::multibandLatencyPolicy,0);process(4096,true);expectEquals(p.activeMultibandLatencyPolicy(),1);
            expect(exact);set(p,id::multibandBypass,0);set(p,id::multibandPhase,0);process(transition,false);expectEquals(p.activeMultibandPhase(),0);
            process(4096,false);expect(finite);if(synthcat::test::trackingAvailable())expectEquals(allocations,0L);
            set(p,id::multibandLatencyPolicy,1);juce::MemoryBlock saved;p.getStateInformation(saved);auto restoredOwner=std::make_unique<SynthCatProcessor>(Mode::selectable);auto& restored=*restoredOwner;restored.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            expectEquals(raw(restored,id::multibandLatencyPolicy),1.f);expectEquals(raw(restored,id::multibandPhase),0.f);prepare(restored,fs,nc);expectEquals(restored.getLatencySamples(),latency);restored.releaseResources();
            set(p,id::multibandLatencyPolicy,0);p.releaseResources();prepare(p,fs,nc);expectEquals(p.activeMultibandLatencyPolicy(),0);expectEquals(p.getLatencySamples(),1416+static_cast<int>(std::llround(fs*.020)));p.releaseResources();
            normal.getStateInformation(saved);p.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));expectEquals(raw(p,id::multibandLatencyPolicy),0.f);expectEquals(raw(p,id::multibandBypass),1.f);
        }
        begin("Live APVTS module output equals standalone dual engine through requests");
        for(int nc:{1,2}){
            auto pOwner=std::make_unique<SynthCatProcessor>(Mode::selectable);auto& p=*pOwner;set(p,id::multibandLatencyPolicy,1);
            synthcat::dsp::ThreeBandModule module(Core::Mode::minimumPhase,p.apvts,true);module.prepare(48000.,2048,nc);
            std::array<ThreeBandSettings,3> dyn{};ThreeBandMixSettings mix;mix.mix=raw(p,id::multibandMix)/100.;
            for(std::size_t k=0;k<3;++k){const auto& b=id::multibandBand[k];
                dyn[k]={{raw(p,b[id::threshold]),raw(p,b[id::ratio]),raw(p,b[id::knee]),raw(p,b[id::attack]),raw(p,b[id::release])},raw(p,b[id::detector])>=.5f?DetectorMode::RMS:DetectorMode::Peak,raw(p,b[id::stereoLink])/100.};
                mix.bands[k]={raw(p,b[id::makeup]),raw(p,b[id::mix])/100.,raw(p,b[id::solo])>=.5f,raw(p,b[id::mute])>=.5f};
            }
            ThreeBandDualPhaseCore ref;expect(ref.prepare(48000.,nc,Core::Mode::minimumPhase,raw(p,id::multibandLowCut),raw(p,id::multibandHighCut),256,dyn,mix));
            juce::AudioBuffer<float> data(nc,257);int pos=0;bool exact=true;
            for(int block=0;block<90;++block){const int n=block%3==0?17:257;
                if(block%5==0){const auto m=block%2?Core::Mode::linearPhase:Core::Mode::minimumPhase;set(p,id::multibandPhase,m==Core::Mode::linearPhase?1.f:0.f);ref.request(m);}
                for(int ch=0;ch<nc;++ch)for(int j=0;j<n;++j)data.setSample(ch,j,sample(pos+j,ch));
                module.process(data.getArrayOfWritePointers(),nc,n);
                for(int j=0;j<n;++j){const auto f=ref.process(sample(pos+j,0),sample(pos+j,nc==1?0:1));exact=exact&&data.getSample(0,j)==f.left&&(nc==1||data.getSample(1,j)==f.right);}pos+=n;
                expectEquals(module.activePhase(),ref.transitioning()?2:ref.requestedMode()==Core::Mode::linearPhase?1:0);
            }expect(exact);
        }
        begin("Unsupported multiband rates: transparent fallback, no extra latency, recovery");
        for(int nc:{1,2})for(auto mode:{Mode::minimumPhase,Mode::linearPhase,Mode::selectable}){
            auto pOwner=std::make_unique<SynthCatProcessor>(mode);auto& p=*pOwner;set(p,id::multibandBypass,0);if(mode==Mode::selectable){set(p,id::multibandLatencyPolicy,1);set(p,id::multibandPhase,1);}
            synthcat::dsp::ThreeBandModule m(mode==Mode::linearPhase?Core::Mode::linearPhase:Core::Mode::minimumPhase,p.apvts,mode==Mode::selectable);
            ThreeBandHistory::Latest last;ThreeBandHistory::Snapshot history;
            juce::AudioBuffer<float> data(nc,2048);bool exact=true;long allocations=0;
            for(double fs:{48000.,32000.,22050.,384000.,0.,-1.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),192000.}){
                m.prepare(fs,2048,nc);const bool supported=fs==48000.||fs==192000.;
                expectEquals(m.activePhase(),supported?(mode==Mode::minimumPhase?0:1):-2);
                expectEquals(m.activeLatencyPolicy(),supported?(mode==Mode::selectable?1:0):-1);
                expect(!m.readHistory(history)&&!m.readTelemetry(last));
                if(!supported)expectEquals(m.getLatencySamples(),0);
                for(int c=0;c<nc;++c)for(int j=0;j<2048;++j)data.setSample(c,j,sample(j,c));
                synthcat::test::ScopedAllocationCounter counter;m.process(data.getArrayOfWritePointers(),nc,2048);allocations+=counter.finish();
                if(supported)expect(m.readHistory(history)&&m.readTelemetry(last));else{expect(!m.readHistory(history)&&!m.readTelemetry(last));for(int c=0;c<nc;++c)for(int j=0;j<2048;++j)exact=exact&&data.getSample(c,j)==sample(j,c);}
            }
            expect(exact);if(synthcat::test::trackingAvailable())expectEquals(allocations,0L);
            for(double fs:{32000.,384000.,48000.}){
                auto referenceOwner=std::make_unique<SynthCatProcessor>();auto& reference=*referenceOwner;prepare(p,fs,nc);prepare(reference,fs,nc);
                if(fs!=48000.){expectEquals(p.activeMultibandPhase(),-2);expectEquals(p.getLatencySamples(),reference.getLatencySamples());
                    juce::AudioBuffer<float> a(nc,4096),b(nc,4096);juce::MidiBuffer midi;bool equal=true;
                    for(int c=0;c<nc;++c)for(int j=0;j<4096;++j){const auto v=sample(j,c);a.setSample(c,j,v);b.setSample(c,j,v);}
                    p.processBlock(a,midi);reference.processBlock(b,midi);for(int c=0;c<nc;++c)for(int j=0;j<4096;++j)equal=equal&&std::isfinite(a.getSample(c,j))&&a.getSample(c,j)==b.getSample(c,j);
                    expect(equal);expect(!p.readMultibandHistory(history)&&!p.readMultibandTelemetry(last));
                }else{expectEquals(p.activeMultibandPhase(),mode==Mode::minimumPhase?0:1);expectEquals(p.getLatencySamples(),reference.getLatencySamples()+(mode==Mode::minimumPhase?0:1216));}
                p.releaseResources();reference.releaseResources();expectEquals(p.activeMultibandPhase(),-1);
            }
        }
        begin("Allocation tracking and irregular host chunks during bypass and reorder");
        if(!synthcat::test::trackingAvailable()){skip("allocation tracking unavailable");return;}
        for(auto mode:{Mode::minimumPhase,Mode::linearPhase}) {
            auto pOwner=std::make_unique<SynthCatProcessor>(mode);auto& p=*pOwner;prepare(p,48000.,2);const int latency=p.getLatencySamples();
            juce::AudioBuffer<float> audio(2,4097);juce::MidiBuffer midi;long allocs=0;bool finite=true;
            for(int i=0;i<32;++i){const int n=i%3==0?17:i%3==1?257:4097;juce::AudioBuffer<float> view(audio.getArrayOfWritePointers(),2,n);
                set(p,id::multibandBypass,i%5==0?1.f:0.f);
                set(p,id::multibandMix,static_cast<float>(i%11*10));
                for(std::size_t k=0;k<3;++k){const auto& b=id::multibandBand[k];const auto event=i+static_cast<int>(k);
                    set(p,b[id::threshold],-float(event%60));set(p,b[id::ratio],1.f+float(event%12));set(p,b[id::knee],float(event%25));
                    set(p,b[id::attack],.1f+float(event%20));set(p,b[id::release],float(1+event*7));set(p,b[id::makeup],float(event%25-12));
                    set(p,b[id::mix],float(event%11*10));set(p,b[id::stereoLink],float(event%11*10));set(p,b[id::detector],float(event%2));
                    set(p,b[id::solo],event%7==0?1.f:0.f);set(p,b[id::mute],event%9==0?1.f:0.f);}
                if(mode==Mode::minimumPhase){set(p,id::multibandLowCut,float(150+i%14*50));set(p,id::multibandHighCut,float(1500+i%14*500));}
                if(i==9)expect(p.getChain().requestOrder({"input_gain","multiband","saturation","compressor","transient_shaper","output_gain","limiter"}));
                for(int ch=0;ch<2;++ch)for(int j=0;j<n;++j)view.setSample(ch,j,sample(i*4097+j,ch));
                synthcat::test::ScopedAllocationCounter counter;p.processBlock(view,midi);allocs+=counter.finish();
                for(int ch=0;ch<2;++ch)for(int j=0;j<n;++j)finite=finite&&std::isfinite(view.getSample(ch,j));}
            expect(finite);expectEquals(allocs,0L);expectEquals(p.getLatencySamples(),latency);p.releaseResources();
        }
    }
};
static ThreeBandProcessorTests tests;
}
