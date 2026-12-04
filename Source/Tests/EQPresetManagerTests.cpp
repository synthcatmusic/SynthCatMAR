#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets/EQPresetState.h"
#include "Presets/EQFactoryPresets.h"
#include "Presets/EQPresetFavourites.h"
#include "SynthCatTest.h"
#include <thread>
#include <cmath>
#include <chrono>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace {
class EQPresetManagerTests final:public synthcat::test::SynthCatTest {
public: EQPresetManagerTests():SynthCatTest("EQ preset manager"){}
void runTest() override {
 using namespace synthcat::eq;
 using P=SynthCatProcessor;using M=P::ExperimentalMultiband;
 auto p=std::make_unique<P>(M::disabled,false,false,true);
 static_assert(sizeof(decltype(factory::makeBank()))<=64,"Factory catalogue must not store all preset snapshots inline");
 begin("Factory catalogue uses bounded automatic storage");
 static const auto bank=factory::makeBank();
 expectEquals(int(bank.size()),int(factory::factoryPresetCount));
 begin("Factory library round trips with real APVTS, other parameters unchanged");
 auto other=p->apvts.getParameter(synthcat::params::id::inputGain); // verified below
 if(!other){expect(false,"input gain present");return;}
 other->setValueNotifyingHost(.73f);const auto original=other->getValue();
 std::vector<std::pair<juce::RangedAudioParameter*,float>> others;for(auto* base:p->getParameters())if(auto* param=dynamic_cast<juce::RangedAudioParameter*>(base))if(!param->paramID.startsWith("eq_"))others.push_back({param,param->getValue()});
 auto* budget=p->apvts.getParameter(hostBudgetId);expect(budget!=nullptr);if(!budget)return;
 for(const auto& item:bank){
    EQPresetState state{item.controls.fixed,0},parsed,actual;
    auto result=decodeEQPreset(encodeEQPreset(state),parsed);expect(result.wasOk(),result.getErrorMessage());
    result=p->applyEQPreset(parsed);expect(result.wasOk(),juce::String::fromUTF8(item.name.data(),int(item.name.size()))+": "+result.getErrorMessage());
    expect(captureEQPreset(p->apvts,actual));
    unsigned required=0;expect(validateEQPreset(actual,48000.,2,required));
    for(const auto& itemValue:others)expectEquals(itemValue.first->getValue(),itemValue.second);expectEquals(budget->getValue(),0.f);
    visitEQPreset(parsed,[&](const juce::String& id,float value){auto* param=p->apvts.getParameter(id);expect(param!=nullptr);if(param)expectWithinAbsoluteError(param->getValue(),param->convertTo0to1(value),1.e-6f);return true;});
 }
 begin("Malformed and incompatible presets do not change existing EQ or other modules");
 EQPresetState previous,check,invalid;expect(captureEQPreset(p->apvts,previous));const auto before=encodeEQPreset(previous);
 expect(decodeEQPreset("{}",invalid).failed());expect(decodeEQPreset("{\"format\":\"SMT-EQ\",\"version\":2,\"parameters\":{}}",invalid).failed());
 invalid.controls.base.bands[0][hz]=std::numeric_limits<float>::quiet_NaN();expect(p->applyEQPreset(invalid).failed());
 expect(captureEQPreset(p->apvts,check));expectEquals(encodeEQPreset(check),before);
 budget->setValueNotifyingHost(budget->convertTo0to1(1.f));EQPresetState tooLarge;tooLarge.controls.base.phase=2;tooLarge.controls.global[linearResolution]=2;
 expect(p->applyEQPreset(tooLarge).failed());expect(captureEQPreset(p->apvts,check));expectEquals(encodeEQPreset(check),before);
 begin("Versioned spectral node preset round trips and legacy migration");
 EQPresetState node,parsed;
 node.controls.base.bands[7][enabled]=1;node.controls.base.bands[7][hz]=750;node.controls.nodeModes[7]=1;node.controls.spectral[0][spEnabled]=1;
 const auto legacyDocument=encodeEQPreset(EQPresetState{}),nodeDocument=encodeEQPreset(node);
 expectEquals(int(juce::JSON::parse(legacyDocument).getProperty("version",0)),1);
 expectEquals(int(juce::JSON::parse(nodeDocument).getProperty("version",0)),2);
 expect(decodeEQPreset(nodeDocument,parsed).wasOk());expectEquals(parsed.controls.nodeModes[7],1.f);
 expect(p->applyEQPreset(parsed).wasOk());expect(captureEQPreset(p->apvts,check));expectEquals(check.controls.nodeModes[7],1.f);expectEquals(check.controls.spectral[0][spEnabled],1.f);
 expect(decodeEQPreset(legacyDocument,parsed).wasOk());expect(p->applyEQPreset(parsed).wasOk());expect(captureEQPreset(p->apvts,check));for(float mode:check.controls.nodeModes)expectEquals(mode,0.f);
 const auto canonicalLegacy=encodeEQPreset(check);
 begin("Version 3 gain round trip and old preset neutral migration");
 EQPresetState withGain;withGain.autoGainDb=-2.75f;const auto gainDocument=encodeEQPreset(withGain);
 expectEquals(int(juce::JSON::parse(gainDocument).getProperty("version",0)),3);
 expect(decodeEQPreset(gainDocument,parsed).wasOk());expectEquals(parsed.autoGainDb,-2.75f);
 expect(p->applyEQPreset(parsed).wasOk());expectWithinAbsoluteError(p->getEQAutoGainDb(),-2.75f,.001f);
 withGain.autoGainDb=13.f;expect(p->applyEQPreset(withGain).failed());
 expect(decodeEQPreset(legacyDocument,parsed).wasOk());expectEquals(parsed.autoGainDb,0.f);expect(p->applyEQPreset(parsed).wasOk());
 node.controls.nodeModes[7]=2;expect(decodeEQPreset(encodeEQPreset(node),parsed).failed());expect(p->applyEQPreset(node).failed());
 node.controls.nodeModes[7]=1;for(auto& r:node.controls.spectral)r[spEnabled]=1;expect(p->applyEQPreset(node).failed());
 expect(captureEQPreset(p->apvts,check));expectEquals(encodeEQPreset(check),canonicalLegacy);
 begin("Factory selection from editor and live reserve protection");
 budget->setValueNotifyingHost(0.f);expect(p->applyEQPreset(EQPresetState{}).wasOk());p->setRateAndBufferSizeDetails(48000.,256);p->prepareToPlay(48000.,256);
 expect(p->applyEQPreset(tooLarge).failed());
 budget->setValueNotifyingHost(budget->convertTo0to1(1.f));expect(p->applyEQPreset(EQPresetState{}).failed());budget->setValueNotifyingHost(0.f);
 const auto initialRevision=p->eqAcceptedRevision();
 auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;e->setEQVisible(true);
 auto* panel=e->findChildWithID("eq_panel");expect(panel!=nullptr);if(!panel)return;
 auto* search=dynamic_cast<juce::TextEditor*>(panel->findChildWithID("eq_preset_search"));auto* select=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_factory_presets"));expect(search&&select);if(!search||!select)return;
 expectEquals(select->getNumItems(),int(factory::factoryPresetCount));search->setText("Air and depth",false);if(search->onTextChange)search->onTextChange();expectEquals(select->getNumItems(),1);select->setSelectedId(13,juce::sendNotificationSync);
 expectWithinAbsoluteError(p->apvts.getRawParameterValue(bandParameterId(0,gain))->load(),.8f,.001f);expectEquals(other->getValue(),original);
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(p->eqAcceptedRevision()==initialRevision&&std::chrono::steady_clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));expect(p->eqAcceptedRevision()>initialRevision);expectEquals(p->eqControlStatus(),1);
 juce::AudioBuffer<float> audio(2,256);juce::MidiBuffer midi;for(int block=0;block<40;++block){audio.clear();p->processBlock(audio,midi);}expectEquals(int(p->eqAppliedRevision()),int(p->eqRequestedBankRevision()));
 begin("Expanded factory categories and appended recipe selection");
 expectEquals(int(bank.size()),212);
 search->setText("Spectral Dynamics",false);if(search->onTextChange)search->onTextChange();expectEquals(select->getNumItems(),15);
 search->setText("Subtle bass foundation",false);if(search->onTextChange)search->onTextChange();expectEquals(select->getNumItems(),1);select->setSelectedId(80,juce::sendNotificationSync);
 expectWithinAbsoluteError(p->apvts.getRawParameterValue(bandParameterId(0,gain))->load(),.6f,.001f);expectEquals(other->getValue(),original);
 search->setText("Hybrid EQ",false);if(search->onTextChange)search->onTextChange();expectEquals(select->getNumItems(),8);
 search->setText("",false);if(search->onTextChange)search->onTextChange();expectEquals(select->getNumItems(),212);
 for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){e->setSize(size.x,size.y);for(const char* id:{"eq_preset_search","eq_factory_presets","eq_preset_save","eq_preset_open"}){auto* c=panel->findChildWithID(id);expect(c&&!c->getBounds().isEmpty()&&panel->getLocalBounds().contains(c->getBounds()));}}
 begin("FineQ branding and session A/B navigation");
 auto* eqPanel=dynamic_cast<synthcat::gui::EQPanel*>(panel);expect(eqPanel!=nullptr);if(!eqPanel)return;
 auto button=[&](const char* id){return dynamic_cast<juce::TextButton*>(panel->findChildWithID(id));};
 auto* prev=button("eq_preset_previous");auto* next=button("eq_preset_next");auto* a=button("eq_compare_a");auto* b=button("eq_compare_b");auto* copy=button("eq_compare_copy");auto* fav=button("eq_preset_favourite");auto* filter=button("eq_preset_favourites_only");expect(prev&&next&&a&&b&&copy&&fav&&filter);if(!prev||!next||!a||!b||!copy||!fav||!filter)return;
 search->setText("Mastering",false);if(search->onTextChange)search->onTextChange();expectEquals(select->getNumItems(),27); // 25 Mastering presets plus two Hybrid EQ names
 select->setSelectedId(13,juce::sendNotificationSync);expectEquals(select->getTextWhenNothingSelected(),juce::String("Air and depth"));expect(fav->isEnabled());
 EQPresetState slotA,slotB,actual;expect(captureEQPreset(p->apvts,slotA));
 next->onClick();expect(select->getTextWhenNothingSelected()!=juce::String("Air and depth"));prev->onClick();expectEquals(select->getTextWhenNothingSelected(),juce::String("Air and depth"));
 b->onClick();expect(b->getToggleState());auto* g=p->apvts.getParameter(bandParameterId(0,gain));g->setValueNotifyingHost(g->convertTo0to1(-3.f));eqPanel->refreshNow();expectEquals(select->getTextWhenNothingSelected(),juce::String("Custom"));expect(!fav->isEnabled());expect(captureEQPreset(p->apvts,slotB));
 a->onClick();expect(a->getToggleState());expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(slotA));expectEquals(select->getTextWhenNothingSelected(),juce::String("Air and depth"));
 b->onClick();expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(slotB));copy->onClick();a->onClick();expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(slotB));
 for(const auto& itemValue:others)expectEquals(itemValue.first->getValue(),itemValue.second);expectEquals(budget->getValue(),0.f);
 for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){e->setSize(size.x,size.y);auto* brand=panel->findChildWithID("eq_fineq_branding");expect(brand&&!brand->getBounds().isEmpty()&&panel->getLocalBounds().contains(brand->getBounds()));for(auto* c:{prev,next,a,b,copy,fav,filter})expect(!c->getBounds().isEmpty()&&panel->getLocalBounds().contains(c->getBounds())&&(!brand||!c->getBounds().intersects(brand->getBounds())));}
 begin("Persistent favourites merge, removal and malformed file protection");
 {juce::TemporaryFile temp(".json");const auto file=temp.getFile();EQPresetFavourites first(file),second(file);expect(first.reload().wasOk());expect(first.toggle(13,212).wasOk());expect(second.reload().wasOk());expect(second.contains(13));expect(second.toggle(204,212).wasOk());expect(first.reload().wasOk());expect(first.contains(13)&&first.contains(204));expect(first.toggle(13,212).wasOk());expect(second.reload().wasOk());expect(!second.contains(13)&&second.contains(204));expect(first.toggle(212,212).wasOk());expect(first.contains(212));expect(first.toggle(213,212).failed());expect(file.replaceWithText("invalid"));expect(second.toggle(1,212).failed());expectEquals(file.loadFileAsString(),juce::String("invalid"));}
 editor.reset();p->releaseResources();
#if SYNTHCAT_EXPECTED_EQ_COUNT == 849
 begin("Preview factory defaults to preset-ready PDC and accepts every stereo factory preset while prepared");
 auto factoryProcessor=std::unique_ptr<juce::AudioProcessor>(createPluginFilter());
 auto* fresh=dynamic_cast<P*>(factoryProcessor.get());expect(fresh!=nullptr);if(!fresh)return;
 auto* freshBudget=fresh->apvts.getParameter(hostBudgetId);expect(freshBudget!=nullptr);if(!freshBudget)return;
 expectEquals(freshBudget->convertFrom0to1(freshBudget->getDefaultValue()),float(factoryPresetBudgetChoice));
 expectEquals(fresh->apvts.getRawParameterValue(hostBudgetId)->load(),float(factoryPresetBudgetChoice));
 fresh->setRateAndBufferSizeDetails(48000.,256);fresh->prepareToPlay(48000.,256);
 const auto pdc=fresh->getLatencySamples();expect(pdc>=int(reservedBudgets[factoryPresetBudgetChoice]));expectEquals(fresh->eqControlStatus(),1);
 for(const auto& item:bank){
    const EQPresetState state{item.controls.fixed,0};unsigned required=0;
    expect(validateEQPreset(state,48000.,2,required));expect(required<=reservedBudgets[factoryPresetBudgetChoice]);
    const auto result=fresh->applyEQPreset(state);expect(result.wasOk(),juce::String::fromUTF8(item.name.data(),int(item.name.size()))+": "+result.getErrorMessage());
    expectEquals(fresh->getLatencySamples(),pdc);
 }
 begin("Hybrid factory preset recalls adaptive and spectral nodes through the editor with reserved PDC");
 {
    auto hybridEditor=std::unique_ptr<juce::AudioProcessorEditor>(fresh->createEditor());
    auto* hybridView=dynamic_cast<SynthCatEditor*>(hybridEditor.get());expect(hybridView!=nullptr);
    if(hybridView){
        hybridView->setEQVisible(true);
        auto* hybridPanel=hybridView->findChildWithID("eq_panel");
        expect(hybridPanel&&hybridPanel->isVisible());
        auto* hybridChoice=hybridPanel?dynamic_cast<juce::ComboBox*>(hybridPanel->findChildWithID("eq_factory_presets")):nullptr;
        expect(hybridChoice!=nullptr);
        if(hybridChoice){
            hybridChoice->setSelectedId(205,juce::sendNotificationSync);
            expectEquals(fresh->apvts.getRawParameterValue(bandParameterId(1,autoThreshold))->load(),1.f);
            expectEquals(fresh->apvts.getRawParameterValue(bandParameterId(1,detector))->load(),1.f);
            expectEquals(fresh->apvts.getRawParameterValue(spectralNodeModeId(2))->load(),1.f);
            expectEquals(fresh->getLatencySamples(),pdc);
        }
    }
 }
 fresh->releaseResources();expect(fresh->applyEQPreset(EQPresetState{}).wasOk());fresh->prepareToPlay(48000.,256);
 begin("Spectral and combined linear spectral presets become active without restarting or changing host PDC");
 auto display=std::make_unique<EQDisplaySnapshot>();juce::AudioBuffer<float> signal(2,256);juce::MidiBuffer notes;unsigned sample=0;
 for(const auto name:{std::string_view("Spectral restraint"),std::string_view("Linear polish plus peaks")}){
    const auto it=std::find_if(bank.begin(),bank.end(),[&](const auto& item){return item.name==name;});expect(it!=bank.end());if(it==bank.end())continue;
    const auto oldAccepted=fresh->eqAcceptedRevision();const auto oldBank=fresh->eqRequestedBankRevision();
    const auto& fixed=it->controls.fixed;
    unsigned nodeSlot=slotCount;
    for(unsigned i=0;i<slotCount;++i)if(fixed.nodeModes[i]!=0.f){nodeSlot=i;break;}
    expect(nodeSlot<slotCount);if(nodeSlot>=slotCount)continue;
    expectEquals(int(std::count_if(fixed.spectral.begin(),fixed.spectral.end(),[](const auto& region){return region[spEnabled]!=0.f;})),0);
    const auto document=encodeEQPreset({fixed,0});EQPresetState nodeRecipe;
    expectEquals(int(juce::JSON::parse(document).getProperty("version",0)),2);
    expect(decodeEQPreset(document,nodeRecipe).wasOk());expectEquals(nodeRecipe.controls.nodeModes[nodeSlot],1.f);
    expect(fresh->applyEQPreset(nodeRecipe).wasOk());
    bool active=false;const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(8);
    while(!active&&std::chrono::steady_clock::now()<limit){
       for(int i=0;i<256;++i){const float x=.1f*float(std::sin(6.283185307179586*4000.*double(sample++)/48000.));signal.setSample(0,i,x);signal.setSample(1,i,x);}
       fresh->processBlock(signal,notes);
       active=fresh->eqAcceptedRevision()>oldAccepted&&fresh->eqRequestedBankRevision()>oldBank&&fresh->eqAppliedRevision()==fresh->eqRequestedBankRevision()&&fresh->readEQDisplay(*display)&&display->spectral.frames>0&&display->spectral.bins>0&&display->spectralNodeActive[nodeSlot];
       if(!active)std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    expect(active,"Spectral bank becomes active");expectEquals(fresh->eqControlStatus(),1);expectEquals(fresh->getLatencySamples(),pdc);
 }
 begin("Unified spectral node becomes active with bank-specific telemetry and unchanged PDC");
 EQPresetState spectralNode;spectralNode.controls.base.bands[7][enabled]=1;spectralNode.controls.base.bands[7][hz]=4000;spectralNode.controls.nodeModes[7]=1;
 spectralNode.controls.spectral[0][spEnabled]=1; // legacy globally off, lane zero reserved
 expect(fresh->applyEQPreset(spectralNode).wasOk());
 bool nodeActive=false;const auto nodeDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(8);
 while(!nodeActive&&std::chrono::steady_clock::now()<nodeDeadline){
    for(int i=0;i<256;++i){const float x=.1f*float(std::sin(6.283185307179586*4000.*double(sample++)/48000.));signal.setSample(0,i,x);signal.setSample(1,i,x);}
    fresh->processBlock(signal,notes);
    nodeActive=fresh->readEQDisplay(*display)&&display->spectralNodeActive[7]&&display->spectralNodePeak[7]>0.f&&display->spectral.frames>0;
    if(!nodeActive)std::this_thread::sleep_for(std::chrono::milliseconds(1));
 }
 expect(nodeActive);if(nodeActive){expectEquals(display->spectral.bandPeak[0],0.f);expectEquals(display->spectral.bandPeak[1],0.f);}
 expectEquals(fresh->getLatencySamples(),pdc);
 fresh->releaseResources();
#endif
}
};static EQPresetManagerTests instance;
}
