#include "PluginEditor.h"
#include "SynthCatTest.h"
#include <chrono>
#include <thread>
namespace {
class FineQSketchTests final:public synthcat::test::SynthCatTest {
public:FineQSketchTests():SynthCatTest("FineQ: EQ Sketch editor"){}
void runTest() override {
    using namespace synthcat::eq;
    using M=SynthCatProcessor::ExperimentalMultiband;
    auto p=std::make_unique<SynthCatProcessor>(M::disabled,false,false,true,2);
    EQPresetState initial;
    // Preserve a configured disabled slot, not just active bands.
    initial.controls.base.bands[0][gain]=2.f;
    expect(p->applyEQPreset(initial).wasOk());
    p->setRateAndBufferSizeDetails(48000.,257);p->prepareToPlay(48000.,257);
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());
    auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
    e->setEQVisible(true);
    auto* panel=dynamic_cast<synthcat::gui::EQPanel*>(e->findChildWithID("eq_panel"));
    expect(panel!=nullptr);if(!panel)return;
    auto* button=dynamic_cast<juce::TextButton*>(panel->findChildWithID("eq_sketch"));
    expect(button&&!button->getBounds().isEmpty());if(!button)return;
    EQPresetState before,after,actual;expect(captureEQPreset(p->apvts,before));
    const auto latency=p->getLatencySamples();
    auto draw=[&]{
        if(!panel->beginSketch()||!panel->beginSketchStroke(.1,.5))return false;
        return panel->updateSketchStroke(.25,.25)&&panel->updateSketchStroke(.4,.5)&&
               panel->updateSketchStroke(.6,.75)&&panel->updateSketchStroke(.8,.5)&&panel->finishSketchStroke();
    };
    auto wait=[&]{
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(std::chrono::steady_clock::now()<deadline){
            panel->refreshNow();
            if(panel->sketchPreview())return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    };
    begin("Drawing and worker preview do not alter host state");
    expect(panel->setVerticalRange(12.));
    expect(draw());expect(wait());const auto* preview=panel->sketchPreview();expect(preview!=nullptr);if(!preview)return;
    const auto count=preview->count;
    expect(count>=2&&count<=8&&preview->valid&&std::isfinite(preview->rms)&&std::isfinite(preview->maximum));
    expectEquals(button->getButtonText(),juce::String("Apply"));
    expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(before));
    expect(!p->parameterHistory.canUndo());expectEquals(p->getLatencySamples(),latency);
    begin("Apply all proposed bands in one undoable transaction");
    expect(panel->applySketch());expect(!panel->sketchPreview());
    expect(captureEQPreset(p->apvts,after));unsigned added=0;auto unchanged=after;
    for(unsigned i=1;i<slotCount;++i)if(after.controls.base.bands[i][enabled]==1.f){
        ++added;const auto& b=after.controls.base.bands[i];
        expect(b[shape]==0.f&&b[dynamic]==0.f&&b[placement]==0.f);
        unchanged.controls.base.bands[i]=before.controls.base.bands[i];
    }
    expectEquals(int(added),int(count));
    expectEquals(encodeEQPreset(unchanged),encodeEQPreset(before));
    expect(panel->selectedGraphBands().count()==count);expectEquals(p->getLatencySamples(),latency);
    expect(e->replayEdit(false));expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(before));
    expect(!p->parameterHistory.canUndo());expect(e->replayEdit(true));expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(after));
    begin("Escape and stale host edits never apply a candidate");
    expect(draw());expect(panel->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));expect(!panel->applySketch());
    expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(after));
    expect(draw());expect(wait());
    auto* changed=p->apvts.getParameter(bandParameterId(0,gain));expect(changed!=nullptr);if(!changed)return;
    changed->setValueNotifyingHost(changed->convertTo0to1(-3.f));
    EQPresetState external;expect(captureEQPreset(p->apvts,external));
    expect(!panel->applySketch());expect(captureEQPreset(p->apvts,actual));expectEquals(encodeEQPreset(actual),encodeEQPreset(external));
    expect(draw());e->setLimiterVisible(true);expect(!panel->applySketch());
    editor.reset();p->releaseResources();
    begin("Prepared non-48-kHz host supports Sketch before audio telemetry");
    for(double sampleRate:{44100.,96000.}){
        p->setRateAndBufferSizeDetails(sampleRate,257);p->prepareToPlay(sampleRate,257);
        editor.reset(p->createEditor());e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
        e->setEQVisible(true);
        panel=dynamic_cast<synthcat::gui::EQPanel*>(e->findChildWithID("eq_panel"));expect(panel!=nullptr);if(!panel)return;
        EQPresetState pausedBefore,pausedAfter;expect(captureEQPreset(p->apvts,pausedBefore));
        panel->refreshNow();
        expectWithinAbsoluteError(panel->frequencyAtView(1.),std::min(sampleRate*.499,30000.),.001);
        expect(panel->beginSketch());expect(panel->beginSketchStroke(.2,.5));expect(panel->updateSketchStroke(.4,.25));
        panel->cancelSketch();expect(!panel->applySketch());
        expect(captureEQPreset(p->apvts,pausedAfter));expectEquals(encodeEQPreset(pausedAfter),encodeEQPreset(pausedBefore));
        editor.reset();p->releaseResources();
    }
}
};static FineQSketchTests instance;
}
