#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "DSP/EQ/EQHostControls.h"
#include "DSP/EQ/EQHostParameters.h"
#include <cmath>
#include <memory>
namespace {
using namespace synthcat::eq;
void setParam(SynthCatProcessor& p,const juce::String& id,float value){if(auto* q=p.apvts.getParameter(id))q->setValueNotifyingHost(q->convertTo0to1(value));}
void prepare(SynthCatProcessor& p){p.setRateAndBufferSizeDetails(48000.,257);p.prepareToPlay(48000.,257);}
void fill(juce::AudioBuffer<float>& b,int offset){for(int i=0;i<b.getNumSamples();++i){const float x=float(.1*std::sin((offset+i)*2.*3.14159265358979323846*1000./48000.));b.setSample(0,i,x);b.setSample(1,i,-x);}}
class EQHostIntegrationTests final : public synthcat::test::SynthCatTest {
public:
 EQHostIntegrationTests():SynthCatTest("Phase 8.9a: experimental EQ host integration"){}
 void runTest() override {
   begin("Opt-in parameter suffix, neutral legacy restore, and unchanged latency");
   auto original=std::make_unique<SynthCatProcessor>();auto eqp=std::make_unique<SynthCatProcessor>(SynthCatProcessor::ExperimentalMultiband::disabled,true);
   expectEquals(eqp->getParameters().size(),original->getParameters().size()+int(slotCount*fieldCount+2));
   for(int i=0;i<original->getParameters().size()-7;++i){auto* a=dynamic_cast<juce::RangedAudioParameter*>(original->getParameters()[i]);auto* b=dynamic_cast<juce::RangedAudioParameter*>(eqp->getParameters()[i]);expect(a&&b&&a->paramID==b->paramID);}
 for(int i=0;i<7;++i){auto* a=dynamic_cast<juce::RangedAudioParameter*>(original->getParameters()[original->getParameters().size()-7+i]);auto* b=dynamic_cast<juce::RangedAudioParameter*>(eqp->getParameters()[eqp->getParameters().size()-7+i]);expect(a&&b&&a->paramID==b->paramID&&a->getVersionHint()==(i==6?17:i==5?16:i==4?15:14)&&b->getVersionHint()==(i==6?17:i==5?16:i==4?15:14));}
   expect(original->getChain().findModule("eq")<0);expect(eqp->getChain().findModule("eq")>=0);
   setParam(*eqp,hostBypassId,0);setParam(*eqp,bandParameterId(0,enabled),1);setParam(*eqp,bandParameterId(0,gain),-12);
   juce::MemoryBlock old;original->getStateInformation(old);eqp->setStateInformation(old.getData(),int(old.getSize()));
   expectEquals(eqp->apvts.getRawParameterValue(hostBypassId)->load(),1.f);expectEquals(eqp->apvts.getRawParameterValue(bandParameterId(0,enabled))->load(),0.f);
   prepare(*original);prepare(*eqp);expectEquals(original->eqControlStatus(),-1);expectEquals(eqp->eqControlStatus(),1);expectEquals(static_cast<int>(eqp->eqAppliedRevision()),1);expectEquals(eqp->getLatencySamples(),original->getLatencySamples());
   juce::MidiBuffer midi;juce::AudioBuffer<float> a(2,257),b(2,257);float diff=0;
   for(int i=0;i<100;++i){fill(a,i*257);b.makeCopyOf(a);original->processBlock(a,midi);eqp->processBlock(b,midi);for(int c=0;c<2;++c)for(int j=0;j<257;++j)diff=std::max(diff,std::abs(a.getSample(c,j)-b.getSample(c,j)));}
   expectEquals(diff,0.f);original->releaseResources();eqp->releaseResources();
   begin("Saved configuration applies a Bell without changing total PDC");
   setParam(*eqp,hostBypassId,0);setParam(*eqp,bandParameterId(0,enabled),1);setParam(*eqp,bandParameterId(0,gain),-12);setParam(*eqp,bandParameterId(0,hz),1000);
   juce::MemoryBlock state;eqp->getStateInformation(state);auto restored=std::make_unique<SynthCatProcessor>(SynthCatProcessor::ExperimentalMultiband::disabled,true);restored->setStateInformation(state.getData(),int(state.getSize()));
   expectEquals(restored->apvts.getRawParameterValue(bandParameterId(0,gain))->load(),-12.f);expectEquals(restored->apvts.getRawParameterValue(hostBypassId)->load(),0.f);
   prepare(*original);prepare(*restored);expectEquals(restored->getLatencySamples(),original->getLatencySamples());double aa=0,bb=0;
   for(int i=0;i<250;++i){fill(a,i*257);b.makeCopyOf(a);original->processBlock(a,midi);restored->processBlock(b,midi);if(i>150)for(int j=0;j<257;++j){aa+=std::pow(a.getSample(0,j),2);bb+=std::pow(b.getSample(0,j),2);}}
   expect(aa>0&&bb>0);expect(std::abs(10.*std::log10(bb/aa)+12.)<.08);original->releaseResources();restored->releaseResources();
 }
};
static EQHostIntegrationTests eqHostIntegrationTests;
}
