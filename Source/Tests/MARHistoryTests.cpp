#include "PluginEditor.h"
#include "SynthCatTest.h"
#include <thread>
namespace {
class MARHistoryTests final:public synthcat::test::SynthCatTest {
public:MARHistoryTests():SynthCatTest("MAR: global history and host gestures"){}
void runTest() override {
 using namespace synthcat::eq;
 using M=SynthCatProcessor::ExperimentalMultiband;
 using Mode=synthcat::gui::fineq::Mode;
 auto p=std::make_unique<SynthCatProcessor>(M::selectable,false,false,true,2);
 p->setRateAndBufferSizeDetails(48000.,257);p->prepareToPlay(48000.,257);
 auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());
 auto* e=dynamic_cast<SynthCatEditor*>(editor.get());
 begin("History buttons are global and parameter gestures survive a tab change");
 expect(e!=nullptr);if(!e)return;
 auto* undo=e->findChildWithID("mar_undo");auto* redo=e->findChildWithID("mar_redo");
 auto* input=p->apvts.getParameter(synthcat::params::id::inputGain);
 auto* drive=p->apvts.getParameter(synthcat::params::id::limiterDrive);
 expect(undo&&redo&&input&&drive);if(!undo||!redo||!input||!drive)return;
 auto edit=[](juce::RangedAudioParameter* a,float v){a->beginChangeGesture();a->setValueNotifyingHost(a->convertTo0to1(v));a->endChangeGesture();};
 const auto i0=input->getValue(),d0=drive->getValue();
 edit(input,3.f);const auto i1=input->getValue();e->setLimiterVisible(true);edit(drive,6.f);const auto d1=drive->getValue();
 e->refreshHistoryButtons();expect(undo->isVisible()&&undo->isEnabled()&&!redo->isEnabled());
 expect(e->replayEdit(false));expectEquals(drive->getValue(),d0);expectEquals(input->getValue(),i1);
 expect(e->replayEdit(false));expectEquals(input->getValue(),i0);
 expect(e->replayEdit(true));expectEquals(input->getValue(),i1);
 expect(e->replayEdit(true));expectEquals(drive->getValue(),d1);
 begin("FineQ automation flags and one host gesture for a complete drag");
 e->setEQVisible(true);auto* panel=dynamic_cast<synthcat::gui::EQPanel*>(e->findChildWithID("eq_panel"));expect(panel!=nullptr);if(!panel)return;
 for(unsigned b=0;b<slotCount;++b){
    for(unsigned f=0;f<fieldCount;++f){auto* param=p->apvts.getParameter(bandParameterId(b,f));expect(param&&param->isAutomatable());}
    for(unsigned f=0;f<spFieldCount;++f){auto* param=p->apvts.getParameter(spectralParameterId(b,f));expect(param&&param->isAutomatable());}
    auto* mode=p->apvts.getParameter(spectralNodeModeId(b));expect(mode&&mode->isAutomatable());
 }
 int automatable=0;for(auto* param:p->getParameters())if(param->isAutomatable())++automatable;
 expectEquals(p->getParameters().size(),927);expectEquals(automatable,925);
 auto* latencyPolicy=p->apvts.getParameter(synthcat::params::id::multibandLatencyPolicy);expect(latencyPolicy&&!latencyPolicy->isAutomatable());
 auto* budget=p->apvts.getParameter(hostBudgetId);expect(budget&&!budget->isAutomatable());
 expect(panel->createBandAt(.5,.4,Mode::stationary));
 auto* g=p->apvts.getParameter(bandParameterId(0,gain));expect(g!=nullptr);if(!g)return;
 struct Probe final:juce::AudioProcessorParameter::Listener{
    juce::RangedAudioParameter* p;int starts=0,ends=0,changes=0;
    explicit Probe(juce::RangedAudioParameter* x):p(x){p->addListener(this);}
    ~Probe()override{p->removeListener(this);}
    void parameterGestureChanged(int,bool start)override{if(start)++starts;else ++ends;}
    void parameterValueChanged(int,float)override{++changes;}
 };
 EQPresetState before,after,actual;expect(captureEQPreset(p->apvts,before));
 {Probe probe(g);expect(panel->beginGroupDrag(0,{}));expect(panel->updateGroupDrag(.01,.03,true));expect(panel->updateGroupDrag(.02,.06,true));
 expect(probe.starts==1&&probe.ends==0&&probe.changes>=2);panel->finishGroupDrag();expect(probe.starts==1&&probe.ends==1);}
 expect(captureEQPreset(p->apvts,after));expect(e->replayEdit(false));expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(before));
 expect(e->replayEdit(true));expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(after));
 begin("Auto Gain is one global undoable parameter edit");
 auto* ag=p->apvts.getParameter(hostAutoGainId);expect(ag&&ag->isAutomatable());
 expect(p->setEQAutoGainDb(-3.f));expectWithinAbsoluteError(p->getEQAutoGainDb(),-3.f,.001f);
 expect(e->replayEdit(false));expectWithinAbsoluteError(p->getEQAutoGainDb(),0.f,.001f);
 expect(e->replayEdit(true));expectWithinAbsoluteError(p->getEQAutoGainDb(),-3.f,.001f);
 expect(p->setEQAutoGainDb(0.f));
 begin("A same-parameter external change at drag end is not recorded as UI history");
 expect(panel->beginGroupDrag(0,{}));expect(panel->updateGroupDrag(.03,.07,true));
 g->setValueNotifyingHost(g->convertTo0to1(-3.f));panel->finishGroupDrag();
 expect(!e->replayEdit(false));expectWithinAbsoluteError(g->convertFrom0to1(g->getValue()),-3.f,.001f);
 begin("Off-message-thread edits invalidate history and cannot be undone by MAR");
 edit(input,2.f);expect(p->parameterHistory.canUndo());
 std::thread worker([&]{input->setValueNotifyingHost(input->convertTo0to1(-2.f));});worker.join();
 expect(!e->replayEdit(false));expectWithinAbsoluteError(input->convertFrom0to1(input->getValue()),-2.f,.001f);
 begin("Editor recreation restores last processing and analysis views per instance");
 e->setEQVisible(true);editor.reset();editor.reset(p->createEditor());e=dynamic_cast<SynthCatEditor*>(editor.get());
 expect(e!=nullptr);if(!e)return;auto* reopened=e->findChildWithID("eq_panel");expect(reopened&&reopened->isVisible());
 e->setCompressorVisible(true);editor.reset();editor.reset(p->createEditor());e=dynamic_cast<SynthCatEditor*>(editor.get());
 expect(e!=nullptr);if(!e)return;reopened=e->findChildWithID("compressor_panel");expect(reopened&&reopened->isVisible());
 e->setStereoViewVisible(true);editor.reset();editor.reset(p->createEditor());e=dynamic_cast<SynthCatEditor*>(editor.get());
 expect(e!=nullptr);if(!e)return;auto* stereo=dynamic_cast<juce::Button*>(e->findChildWithID("stereo_view"));expect(stereo&&stereo->isVisible()&&stereo->getToggleState());
 auto* processing=dynamic_cast<juce::TextButton*>(e->findChildWithID("processing_mode"));expect(processing!=nullptr);
 if(processing){processing->onClick();reopened=e->findChildWithID("compressor_panel");expect(reopened&&reopened->isVisible());}
 auto independent=std::make_unique<SynthCatProcessor>(M::selectable,false,false,true,2);expect(!independent->getEditorNavigation().processing);
 editor.reset();p->releaseResources();
}
};static MARHistoryTests instance;
}
