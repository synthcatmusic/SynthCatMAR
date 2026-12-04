#include "PluginEditor.h"
#include "SynthCatTest.h"
namespace {
class FineQBandAuditionTests final:public synthcat::test::SynthCatTest {
public:FineQBandAuditionTests():SynthCatTest("FineQ: temporary band audition"){}
void runTest() override {
 using namespace synthcat::eq;
 using M=SynthCatProcessor::ExperimentalMultiband;
 auto p=std::make_unique<SynthCatProcessor>(M::disabled,false,false,true,2);
 auto ref=std::make_unique<SynthCatProcessor>(M::disabled,false,false,true,2);
 EQPresetState state;state.controls.base.bands[0][enabled]=1.f;state.controls.base.bands[0][hz]=1000.f;state.controls.base.bands[0][q]=4.f;
 begin("Post-master audition, independent metering and momentary UI");
 for(auto* a:{p.get(),ref.get()}){expect(a->applyEQPreset(state).wasOk());a->setRateAndBufferSizeDetails(48000.,257);a->prepareToPlay(48000.,257);}
 const int latency=p->getLatencySamples();
 auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
 e->setEQVisible(true);auto* panel=dynamic_cast<synthcat::gui::EQPanel*>(e->findChildWithID("eq_panel"));expect(panel!=nullptr);if(!panel)return;
 panel->selectGraphNode(0,synthcat::gui::fineq::Action::select);panel->refreshNow();
 auto* button=dynamic_cast<juce::Button*>(panel->findChildWithID("eq_band_solo"));expect(button&&button->isEnabled()&&!button->getBounds().isEmpty());if(!button)return;
 juce::AudioBuffer<float> x(2,257),y(2,257);juce::MidiBuffer midi;unsigned clock=0;
 auto feed=[&](int blocks){bool exact=true,meters=true;double wet=0.,dry=0.;for(int b=0;b<blocks;++b){
    for(int j=0;j<257;++j){const double t=double(clock++)/48000.;const auto v=float(.15*std::sin(6.283185307179586*1000.*t)+.15*std::sin(6.283185307179586*8000.*t));x.setSample(0,j,v);x.setSample(1,j,-v*.5f);}
    y.makeCopyOf(x,true);p->processBlock(x,midi);ref->processBlock(y,midi);meters&=p->outputPeak.take()==ref->outputPeak.take();
    for(int ch=0;ch<2;++ch)for(int j=0;j<257;++j){const auto a=x.getSample(ch,j),v=y.getSample(ch,j);exact&=a==v;wet+=double(a)*a;dry+=double(v)*v;}
 }expect(meters,"master peak unaffected");return std::pair<bool,double>{exact,dry>0.?std::sqrt(wet/dry):1.};};
 expect(feed(100).first);expect(!p->startBandSolo(1));expect(!p->startBandSolo(24));
 juce::MemoryBlock before,after;p->getStateInformation(before);
 button->setState(juce::Button::buttonDown);expect(p->bandSoloRequested());feed(10);auto audible=feed(30);expect(p->bandSoloActive());expect(!audible.first&&audible.second>.25&&audible.second<.45);
 p->getStateInformation(after);expect(before==after);expectEquals(p->getLatencySamples(),latency);expect(!p->parameterHistory.canUndo());
 button->setState(juce::Button::buttonNormal);expect(!p->bandSoloRequested());feed(10);expect(!p->bandSoloActive());expect(feed(3).first);
 begin("Offline, hidden editor and incompatible monitor modes cancel audition");
 expect(p->startBandSolo(0));feed(6);p->setNonRealtime(true);expect(feed(1).first);expect(!p->bandSoloActive()&&!p->bandSoloRequested());expect(!p->startBandSolo(0));p->setNonRealtime(false);expect(feed(2).first);
 expect(p->startBandSolo(0));feed(6);e->setLimiterVisible(true);expect(!p->bandSoloRequested());feed(10);expect(feed(2).first);
 p->setMonitorMode(SynthCatProcessor::MonitorMode::Mid);expect(!p->startBandSolo(0));p->setMonitorMode(SynthCatProcessor::MonitorMode::Stereo);
 e->setEQVisible(true);expect(p->startBandSolo(0));feed(6);editor.reset();expect(!p->bandSoloRequested());feed(10);expect(feed(2).first);
 begin("Local/global bypass and project state restore cancel audition");
 auto changeBypass=[](SynthCatProcessor& owner,const juce::String& id,bool value){
    auto* param=owner.apvts.getParameter(id);if(!param)return false;
    param->setValueNotifyingHost(param->convertTo0to1(value?1.f:0.f));return true;
 };
 for(const auto& id:{juce::String(hostBypassId),juce::String(synthcat::params::id::globalBypass)}){
    expect(p->startBandSolo(0));feed(6);
    expect(changeBypass(*p,id,true)&&changeBypass(*ref,id,true));
    expect(feed(1).first);expect(!p->bandSoloActive()&&!p->bandSoloRequested());expect(!p->startBandSolo(0));
    expect(changeBypass(*p,id,false)&&changeBypass(*ref,id,false));feed(20);
 }
 expect(p->startBandSolo(0));feed(6);p->setStateInformation(before.getData(),int(before.getSize()));
 ref->setStateInformation(before.getData(),int(before.getSize()));
 expect(!p->bandSoloRequested());feed(10);expect(!p->bandSoloActive());
 p->releaseResources();ref->releaseResources();expect(!p->bandSoloActive()&&!p->bandSoloRequested());expect(!p->startBandSolo(0));
}
};static FineQBandAuditionTests instance;
}
