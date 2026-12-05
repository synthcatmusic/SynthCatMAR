#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "DSP/EQ/AutomaticEQHostControls.h"
#include "DSP/EQ/EQHostParameters.h"
#include "Presets/EQPresetState.h"
#include <chrono>
#include <thread>
namespace {
using namespace synthcat::eq;
class EQAutomaticHostIntegrationTests final:public synthcat::test::SynthCatTest {
public:EQAutomaticHostIntegrationTests():SynthCatTest("Phase 8.9e: automatic EQ host integration"){}
void runTest()override{
 using M=SynthCatProcessor::ExperimentalMultiband;
 begin("Append-only host IDs and state restore");
 auto old=std::make_unique<SynthCatProcessor>(M::disabled,false,true);
 auto p=std::make_unique<SynthCatProcessor>(M::disabled,false,false,true);
 expectEquals(p->getParameters().size(),old->getParameters().size()+2+int(slotCount));
 for(int i=0;i<old->getParameters().size()-7;++i){auto* a=dynamic_cast<juce::RangedAudioParameter*>(old->getParameters()[i]);auto* b=dynamic_cast<juce::RangedAudioParameter*>(p->getParameters()[i]);expect(a&&b&&a->paramID==b->paramID);}
 for(int i=0;i<7;++i){auto* a=dynamic_cast<juce::RangedAudioParameter*>(old->getParameters()[old->getParameters().size()-7+i]);auto* b=dynamic_cast<juce::RangedAudioParameter*>(p->getParameters()[p->getParameters().size()-7+i]);expect(a&&b&&a->paramID==b->paramID&&a->getVersionHint()==(i==6?17:i==5?16:i==4?15:14)&&b->getVersionHint()==(i==6?17:i==5?16:i==4?15:14));}
 for(unsigned i=0;i<slotCount;++i){auto* mode=dynamic_cast<juce::RangedAudioParameter*>(p->getParameters()[old->getParameters().size()-7+1+int(i)]);expect(mode&&mode->paramID==spectralNodeModeId(i)&&mode->getVersionHint()==12&&mode->getDefaultValue()==0.f&&mode->isAutomatable());}
 auto set=[&](const juce::String& id,float value){auto* q=p->apvts.getParameter(id);expect(q!=nullptr);if(q)q->setValueNotifyingHost(q->convertTo0to1(value));};
 auto* ag=dynamic_cast<juce::RangedAudioParameter*>(p->getParameters()[p->getParameters().size()-8]);expect(ag&&ag->paramID==hostAutoGainId&&ag->getVersionHint()==13&&ag->isAutomatable());
 set(hostAutoGainId,-2.5f);set(hostBudgetId,1);set(bandParameterId(0,enabled),1);set(bandParameterId(0,gain),-6);set(hostBypassId,0);
 juce::MemoryBlock state;p->getStateInformation(state);auto restored=std::make_unique<SynthCatProcessor>(M::disabled,false,false,true);restored->setStateInformation(state.getData(),int(state.getSize()));
 expectWithinAbsoluteError(restored->getEQAutoGainDb(),-2.5f,.001f);
 expectEquals(restored->apvts.getRawParameterValue(hostBudgetId)->load(),1.f);expectEquals(restored->apvts.getRawParameterValue(bandParameterId(0,gain))->load(),-6.f);
 begin("Control worker accepts edits without changing PDC");
 for(auto* q:{old.get(),p.get()}){q->setRateAndBufferSizeDetails(48000.,257);q->prepareToPlay(48000.,257);}
 const int base=old->getLatencySamples();expectEquals(p->getLatencySamples(),base+4096);expectEquals(p->eqControlStatus(),1);
 auto wait=[&](auto pred){const auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!pred()&&std::chrono::steady_clock::now()<end)std::this_thread::sleep_for(std::chrono::milliseconds(5));return pred();};
 const auto revision=p->eqAcceptedRevision();set(bandParameterId(0,gain),-12);expect(wait([&]{return p->eqAcceptedRevision()>revision&&p->eqControlStatus()==1;}));expectEquals(int(p->eqRequestedBankRevision()),1);
 set(hostPhaseId,2);set(fixedFields[linearResolution].id,0);expect(wait([&]{return p->eqRequestedBankRevision()>1&&p->eqControlStatus()==1;}));
 juce::AudioBuffer<float> b(2,257);juce::MidiBuffer midi;for(int i=0;i<150;++i){b.clear();p->processBlock(b,midi);}expectEquals(int(p->eqAppliedRevision()),int(p->eqRequestedBankRevision()));expectEquals(p->getLatencySamples(),base+4096);
 set(fixedFields[linearResolution].id,2);expect(wait([&]{return p->eqControlStatus()==4;}));expectEquals(p->getLatencySamples(),base+4096);
 p->releaseResources();old->releaseResources();
 begin("Legacy restore defaults to minimum budget");
 juce::MemoryBlock legacy;old->getStateInformation(legacy);p->setStateInformation(legacy.getData(),int(legacy.getSize()));expectEquals(p->apvts.getRawParameterValue(hostBudgetId)->load(),0.f);
 begin("Spectral node project state and legacy migration");
 EQPresetState node;node.controls.base.bands[7][enabled]=1;node.controls.nodeModes[7]=1;
 expect(p->applyEQPreset(node).wasOk());juce::MemoryBlock nodeState;p->getStateInformation(nodeState);
 expect(p->applyEQPreset(EQPresetState{}).wasOk());p->setStateInformation(nodeState.getData(),int(nodeState.getSize()));
 expectEquals(p->apvts.getRawParameterValue(spectralNodeModeId(7))->load(),1.f);
 p->setStateInformation(legacy.getData(),int(legacy.getSize()));
 for(unsigned i=0;i<slotCount;++i)expectEquals(p->apvts.getRawParameterValue(spectralNodeModeId(i))->load(),0.f);
 expectWithinAbsoluteError(p->getEQAutoGainDb(),0.f,.001f);
 begin("Rejected prepare invalidates prior bank display; valid prepare restores it");
 set(hostPhaseId,0);set(hostBudgetId,1);p->prepareToPlay(48000.,257);
 EQDisplaySnapshot display;expect(p->eqAcceptedRevision()>0);expect(p->readEQDisplay(display));p->releaseResources();expect(p->eqAcceptedRevision()==0u);
 set(hostPhaseId,2);set(fixedFields[linearResolution].id,2);p->prepareToPlay(48000.,257);
 expectEquals(p->eqControlStatus(),4);expect(p->eqAcceptedRevision()==0u);expect(!p->readEQDisplay(display));p->releaseResources();
 set(hostBudgetId,2);p->prepareToPlay(48000.,257);expectEquals(p->eqControlStatus(),1);expect(p->eqAcceptedRevision()>0);expect(p->readEQDisplay(display));expect(display.latency==12000u);
 begin("Bulk preset changes preserve PDC while prepared");
 const auto retainedLatency=p->getLatencySamples();
 juce::MemoryBlock compatible;p->getStateInformation(compatible);
 auto incompatible=SynthCatProcessor::getXmlFromBinary(compatible.getData(),int(compatible.getSize()));
 if(incompatible){
     for(auto* child:incompatible->getChildIterator())if(child->getStringAttribute("id")==hostBudgetId)child->setAttribute("value",1);
     juce::MemoryBlock badPreset;SynthCatProcessor::copyXmlToBinary(*incompatible,badPreset);
     p->setStateInformation(badPreset.getData(),int(badPreset.getSize()));
     expect(wait([&]{return p->eqControlStatus()==4;}));expectEquals(p->getLatencySamples(),retainedLatency);
     const auto oldRevision=p->eqAcceptedRevision();
     p->setStateInformation(compatible.getData(),int(compatible.getSize()));
     expect(wait([&]{return p->eqControlStatus()==1&&p->eqAcceptedRevision()>oldRevision;}));expectEquals(p->getLatencySamples(),retainedLatency);
 }else expect(false,"saved preset XML");
 p->releaseResources();

}
};static EQAutomaticHostIntegrationTests instance;
}
