#include "PluginEditor.h"
#include "SynthCatTest.h"
#include <thread>
namespace {
// Component::findChildWithID only searches direct children. Test the actual
// nested controls, including labelled knobs, inspector viewport and Match.
juce::Component* findDescendant(juce::Component& parent,const juce::String& id)
{
    if(auto* direct=parent.findChildWithID(id))return direct;
    for(int i=0;i<parent.getNumChildComponents();++i)
        if(auto* match=findDescendant(*parent.getChildComponent(i),id))return match;
    return nullptr;
}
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
 expectEquals(p->getParameters().size(),934);expectEquals(automatable,931);
  auto* style=p->apvts.getParameter(synthcat::params::id::compressorStyle);expect(style&&style->isAutomatable());
  auto* lookahead=p->apvts.getParameter(synthcat::params::id::compressorLookahead);expect(lookahead&&!lookahead->isAutomatable());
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
 begin("Compressor graph edits share host gestures, undo and lifecycle");
 e->setCompressorVisible(true);
 auto* compressor=dynamic_cast<synthcat::gui::CompressorPanel*>(e->findChildWithID("compressor_panel"));
 expect(compressor&&compressor->isVisible());
 if(compressor){
    using Field=synthcat::gui::CompressorPanel::CurveField;
    auto bounds=compressor->curveEditBounds();
    expect(bounds.getWidth()>=80.f&&bounds.getHeight()>=64.f);
    auto* threshold=p->apvts.getParameter(synthcat::params::id::compressorThreshold);
    auto* ratio=p->apvts.getParameter(synthcat::params::id::compressorRatio);
    auto* knee=p->apvts.getParameter(synthcat::params::id::compressorKnee);
    expect(threshold&&ratio&&knee);
    if(threshold&&ratio&&knee){
        const auto original=threshold->getValue();
        const auto r0=ratio->getValue(),k0=knee->getValue();
        const auto latency=p->getLatencySamples();
        {
            Probe probe(threshold);
            expect(compressor->beginCurveEdit(Field::threshold));
            expect(compressor->updateCurveEdit(-bounds.getWidth()/8.,0.));
            expect(compressor->updateCurveEdit(-bounds.getWidth()/4.,0.));
            expect(probe.starts==1&&probe.ends==0&&probe.changes>=2);
            compressor->endCurveEdit();expect(probe.starts==1&&probe.ends==1);
        }
        const auto moved=threshold->getValue();
        expectWithinAbsoluteError(threshold->convertFrom0to1(moved),-38.f,.11f);
        expectEquals(ratio->getValue(),r0);expectEquals(knee->getValue(),k0);
        expect(e->replayEdit(false));expectEquals(threshold->getValue(),original);
        expect(e->replayEdit(true));expectEquals(threshold->getValue(),moved);
        expect(e->replayEdit(false));expectEquals(threshold->getValue(),original);
        expect(compressor->beginCurveEdit(Field::ratio));
        expect(compressor->updateCurveEdit(0.,(bounds.getHeight()-46.)*std::log(2.)/std::log(40.)));
        compressor->endCurveEdit();expectWithinAbsoluteError(ratio->convertFrom0to1(ratio->getValue()),4.f,.011f);
        expect(e->replayEdit(false));expectEquals(ratio->getValue(),r0);
        expect(compressor->beginCurveEdit(Field::knee));
        expect(compressor->updateCurveEdit(-bounds.getWidth()/32.,0.));
        compressor->endCurveEdit();expectWithinAbsoluteError(knee->convertFrom0to1(knee->getValue()),11.f,.11f);
        expect(e->replayEdit(false));expectEquals(knee->getValue(),k0);
        expect(compressor->beginCurveEdit(Field::threshold));
        expect(compressor->updateCurveEdit(-bounds.getWidth()/8.,0.));
        threshold->setValueNotifyingHost(threshold->convertTo0to1(-30.f));
        expect(!compressor->updateCurveEdit(0.,0.));expect(!compressor->curveEditActive());
        expect(!e->replayEdit(false));expectWithinAbsoluteError(threshold->convertFrom0to1(threshold->getValue()),-30.f,.11f);
        expect(compressor->beginCurveEdit(Field::knee));
        auto* history=dynamic_cast<juce::TextButton*>(compressor->findChildWithID("compressor_history_view"));
        expect(history!=nullptr);if(history){history->onClick();expect(!compressor->curveEditActive());expect(!compressor->beginCurveEdit(Field::knee));history->onClick();}
        expect(compressor->beginCurveEdit(Field::ratio));e->setEQVisible(true);expect(!compressor->curveEditActive());
        expectEquals(p->getLatencySamples(),latency);
    }
 }
 e->setCompressorVisible(true);
 begin("Style-specific compressor preset recall is one Undo/Redo transaction");
 if(compressor){
    namespace pid=synthcat::params::id;
    const std::array<const char*,8> ids{pid::compressorThreshold,pid::compressorRatio,pid::compressorKnee,pid::compressorAttack,pid::compressorRelease,pid::compressorMix,pid::compressorDetector,pid::compressorStyle};
    std::array<float,8> before{},after{};
    auto* choice=dynamic_cast<juce::ComboBox*>(compressor->findChildWithID("compressor_preset"));
    expect(choice!=nullptr);
    if(choice){
        for(std::size_t i=0;i<ids.size();++i)before[i]=p->apvts.getParameter(ids[i])->getValue();
        choice->setSelectedId(21,juce::sendNotificationSync);
        for(std::size_t i=0;i<ids.size();++i)after[i]=p->apvts.getParameter(ids[i])->getValue();
        expect(before!=after);expectEquals(p->apvts.getRawParameterValue(pid::compressorStyle)->load(),4.f);
        expect(p->parameterHistory.canUndo(),"Preset must be recorded before replay");
        expect(e->replayEdit(false),"Undo must report success even when default raw APVTS values snap");
        for(std::size_t i=0;i<ids.size();++i)expectEquals(p->apvts.getParameter(ids[i])->getValue(),before[i]);
        expect(p->parameterHistory.canRedo(),"Successful Undo must retain Redo");
        expect(e->replayEdit(true));
        for(std::size_t i=0;i<ids.size();++i)expectEquals(p->apvts.getParameter(ids[i])->getValue(),after[i]);
        expect(e->replayEdit(false));
    }
 }
 e->setEQVisible(true);
 begin("Host parameter mapping follows selection and never maps latency policies or nonparameter controls");
 auto maps=[&](const char* componentID,const juce::String& parameterID){
     auto* control=findDescendant(*e,componentID);auto* parameter=p->apvts.getParameter(parameterID);
     expect(control&&parameter,juce::String(componentID));if(control&&parameter)expectEquals(e->getControlParameterIndex(*control),parameter->getParameterIndex());
 };
 auto unmapped=[&](const char* id){auto* control=findDescendant(*e,id);expect(control!=nullptr,id);if(control)expectEquals(e->getControlParameterIndex(*control),-1);};
 maps(synthcat::params::id::inputGain,synthcat::params::id::inputGain);
 maps(synthcat::params::id::globalBypass,synthcat::params::id::globalBypass);
 auto* selector=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_band_select"));expect(selector!=nullptr);
 if(selector)for(int slot:{1,3,24,1}){
     selector->setSelectedId(slot,juce::sendNotificationSync);
     maps("eq_edit_gain",bandParameterId(unsigned(slot-1),gain));
     maps("eq_edit_frequency",bandParameterId(unsigned(slot-1),hz));
     maps("eq_edit_q",bandParameterId(unsigned(slot-1),q));
     maps("eq_edit_order",bandParameterId(unsigned(slot-1),order));
     maps("eq_float_range",bandParameterId(unsigned(slot-1),range));
 }
 unmapped("eq_budget");unmapped("eq_band_select");unmapped("eq_band_mode");
 panel->setAdvancedInspectorVisible(true);
 auto* inspectorPage=dynamic_cast<juce::ComboBox*>(findDescendant(*panel,"eq_inspector_page"));
 auto* regionSelector=dynamic_cast<juce::ComboBox*>(findDescendant(*panel,"eq_region_select"));
 expect(inspectorPage&&regionSelector);
 if(inspectorPage&&regionSelector){
     inspectorPage->setSelectedId(3,juce::sendNotificationSync);
     regionSelector->setSelectedId(7,juce::sendNotificationSync);
     maps("eq_region_low",spectralParameterId(6,spLow));
 }
 panel->setMatchVisible(true);maps(hostAutoGainId,hostAutoGainId);
 auto* applied=dynamic_cast<juce::Slider*>(findDescendant(*panel,hostAutoGainId));expect(applied&&applied->isVisible());
 if(applied){expect(!applied->getBounds().isEmpty());applied->setValue(-2.5,juce::sendNotificationSync);expectWithinAbsoluteError(p->getEQAutoGainDb(),-2.5f,.001f);}
 panel->setMatchVisible(false);e->setLimiterVisible(true);
 maps(synthcat::params::id::limiterDrive,synthcat::params::id::limiterDrive);

 begin("Host menu requests use the actual automatable parameter and safe fallback");
 struct TestMenu final:juce::HostProvidedContextMenu{
     juce::PopupMenu getEquivalentPopupMenu()const override{juce::PopupMenu m;m.addItem(1,"Host automation");return m;}
     void showNativeMenu(juce::Point<int>)const override{}
 };
 struct TestContext final:juce::AudioProcessorEditorHostContext{
     mutable const juce::AudioProcessorParameter* requested=nullptr;bool available=true;
     std::unique_ptr<juce::HostProvidedContextMenu> getContextMenuForParameter(const juce::AudioProcessorParameter* param)const override{
         requested=param;if(available)return std::make_unique<TestMenu>();return {};
     }
 } host;
 e->setHostContext(&host);
 const auto currentGain=ag->getValue();
 auto menu=synthcat::gui::makeHostParameterMenu(*e,*ag);expectEquals(menu.getNumItems(),1);expect(host.requested==ag);
 host.requested=nullptr;expectEquals(synthcat::gui::makeHostParameterMenu(*e,*budget).getNumItems(),0);expect(host.requested==nullptr);
 host.available=false;expect(synthcat::gui::makeHostParameterMenu(*e,*ag).getNumItems()>=2);
 expectEquals(ag->getValue(),currentGain);e->setHostContext(nullptr);
 expect(synthcat::gui::makeHostParameterMenu(*e,*ag).getNumItems()>=2);

 begin("Right click consumes the full slider gesture without editing");
 synthcat::gui::HostSlider probeSlider;probeSlider.setRange(-12.,12.,.01);probeSlider.setValue(3.,juce::dontSendNotification);
 probeSlider.setDoubleClickReturnValue(true,0.);probeSlider.setBounds(0,0,100,20);
 const auto now=juce::Time::getCurrentTime();
 const juce::MouseEvent right(juce::Desktop::getInstance().getMainMouseSource(),{90.f,5.f},juce::ModifierKeys(juce::ModifierKeys::rightButtonModifier),
     0.f,0.f,0.f,0.f,0.f,&probeSlider,&probeSlider,now,{90.f,5.f},now,2,true);
 probeSlider.mouseDown(right);probeSlider.mouseDrag(right);probeSlider.mouseUp(right);probeSlider.mouseDoubleClick(right);
 expectEquals(probeSlider.getValue(),3.);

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

 begin("Editor recreation remembers logical size per instance without parameter changes");
 expectEquals(e->getWidth(),1000);expectEquals(e->getHeight(),580);
 const auto gainBeforeResize=input->getValue();
 for(const auto size:{juce::Point<int>(1240,760),juce::Point<int>(880,560),juce::Point<int>(1800,1100),juce::Point<int>(1370,845)}){
     e->setSize(size.x,size.y);
     expectEquals(p->getEditorSize().width,size.x);expectEquals(p->getEditorSize().height,size.y);
     editor.reset();editor.reset(p->createEditor());e=dynamic_cast<SynthCatEditor*>(editor.get());
     expect(e!=nullptr);if(!e)return;
     expectEquals(e->getWidth(),size.x);expectEquals(e->getHeight(),size.y);
     expectEquals(input->getValue(),gainBeforeResize);
     auto* active=e->findChildWithID("compressor_panel");expect(active&&active->isVisible());
 }
 expectEquals(independent->getEditorSize().width,1000);expectEquals(independent->getEditorSize().height,580);
 {
     auto otherEditor=std::unique_ptr<juce::AudioProcessorEditor>(independent->createEditor());
     expect(otherEditor!=nullptr);
     if(otherEditor){expectEquals(otherEditor->getWidth(),1000);expectEquals(otherEditor->getHeight(),580);otherEditor->setSize(1100,650);}
 }
 expectEquals(p->getEditorSize().width,1370);expectEquals(p->getEditorSize().height,845);
 expectEquals(independent->getEditorSize().width,1100);expectEquals(independent->getEditorSize().height,650);
 editor.reset();
 p->setEditorSize({-1,99999});
 expectEquals(p->getEditorSize().width,880);expectEquals(p->getEditorSize().height,1100);
 editor.reset(p->createEditor());expectEquals(editor->getWidth(),880);expectEquals(editor->getHeight(),1100);
 editor.reset();p->releaseResources();
}
};static MARHistoryTests instance;
}
