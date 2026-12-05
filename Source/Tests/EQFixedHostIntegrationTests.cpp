#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "DSP/EQ/FixedEQHostControls.h"
#include "DSP/EQ/EQHostParameters.h"
#include <memory>
namespace {
using namespace synthcat::eq;
class EQFixedHostIntegrationTests final : public synthcat::test::SynthCatTest {
public:
 EQFixedHostIntegrationTests():SynthCatTest("Phase 8.9c: fixed EQ APVTS/PDC"){}
 void runTest() override {
   using M=SynthCatProcessor::ExperimentalMultiband;
   begin("Append-only parameter IDs and recall");
   auto original=std::make_unique<SynthCatProcessor>(M::disabled,true);
   auto fixed=std::make_unique<SynthCatProcessor>(M::disabled,false,true);
   expectEquals(fixed->getParameters().size(),original->getParameters().size()+int(fixedFieldCount+slotCount*spFieldCount));
   for(int i=0;i<original->getParameters().size()-7;++i){auto* a=dynamic_cast<juce::RangedAudioParameter*>(original->getParameters()[i]);auto* b=dynamic_cast<juce::RangedAudioParameter*>(fixed->getParameters()[i]);expect(a&&b&&a->paramID==b->paramID);}
 for(int i=0;i<7;++i){auto* a=dynamic_cast<juce::RangedAudioParameter*>(original->getParameters()[original->getParameters().size()-7+i]);auto* b=dynamic_cast<juce::RangedAudioParameter*>(fixed->getParameters()[fixed->getParameters().size()-7+i]);expect(a&&b&&a->paramID==b->paramID&&a->getVersionHint()==(i==6?17:i==5?16:i==4?15:14)&&b->getVersionHint()==(i==6?17:i==5?16:i==4?15:14));}
   auto set=[&](const juce::String& id,float value){auto* p=fixed->apvts.getParameter(id);expect(p!=nullptr);if(p)p->setValueNotifyingHost(p->convertTo0to1(value));};
   set(hostPhaseId,2);set(fixedFields[spectralEnabled].id,1);set(spectralParameterId(0,spEnabled),1);set(spectralParameterId(0,spSource),2);
   juce::MemoryBlock state;fixed->getStateInformation(state);auto restored=std::make_unique<SynthCatProcessor>(M::disabled,false,true);restored->setStateInformation(state.getData(),int(state.getSize()));
   expectEquals(restored->apvts.getRawParameterValue(hostPhaseId)->load(),2.f);expectEquals(restored->apvts.getRawParameterValue(spectralParameterId(0,spSource))->load(),2.f);
   begin("Stopped prepare publishes total PDC; runtime edits do not change it");
   for(auto* p:{original.get(),fixed.get(),restored.get()}){p->setRateAndBufferSizeDetails(48000.,257);p->prepareToPlay(48000.,257);}
   const int base=original->getLatencySamples();expectEquals(fixed->getLatencySamples(),base+4864);expectEquals(restored->getLatencySamples(),fixed->getLatencySamples());expectEquals(fixed->eqControlStatus(),1);
   set(hostPhaseId,0);set(fixedFields[spectralEnabled].id,0);juce::AudioBuffer<float> b(2,257);b.clear();juce::MidiBuffer midi;fixed->processBlock(b,midi);expectEquals(fixed->getLatencySamples(),base+4864);
   fixed->releaseResources();fixed->prepareToPlay(48000.,257);expectEquals(fixed->getLatencySamples(),base);expectEquals(fixed->eqControlStatus(),1);
   begin("Legacy restore disables the new module on next prepare");
   juce::MemoryBlock old;original->getStateInformation(old);fixed->setStateInformation(old.getData(),int(old.getSize()));expectEquals(fixed->apvts.getRawParameterValue(fixedFields[spectralEnabled].id)->load(),0.f);expectEquals(fixed->apvts.getRawParameterValue(hostBypassId)->load(),1.f);
   original->releaseResources();fixed->releaseResources();restored->releaseResources();
 }
};
static EQFixedHostIntegrationTests test;
}
