#include "PluginEditor.h"
#include "SynthCatTest.h"
#include <chrono>
#include <thread>
namespace {
class FineQSpectrumGrabTests final:public synthcat::test::SynthCatTest {
public:FineQSpectrumGrabTests():SynthCatTest("FineQ: Spectrum Grab"){}
void runTest() override {
    using namespace synthcat::eq;
    using M=SynthCatProcessor::ExperimentalMultiband;
    auto p=std::make_unique<SynthCatProcessor>(M::disabled,false,false,true,2);
    begin("Freeze a measured output spectrum and create one neutral Bell");
    EQPresetState initial;expect(p->applyEQPreset(initial).wasOk());
    p->setRateAndBufferSizeDetails(48000.,257);p->prepareToPlay(48000.,257);
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
    e->setEQVisible(true);
    auto* panel=dynamic_cast<synthcat::gui::EQPanel*>(e->findChildWithID("eq_panel"));
    expect(panel!=nullptr);if(!panel)return;
    auto* grab=dynamic_cast<juce::Button*>(panel->findChildWithID("eq_spectrum_grab"));
    auto* view=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_spectrum_view"));
    expect(grab&&view);if(!grab||!view)return;
    view->setSelectedId(3,juce::sendNotificationSync);
    const int latency=p->getLatencySamples();
    EQPresetState before,after,restored;expect(captureEQPreset(p->apvts,before));
    expect(!panel->beginSpectrumGrab());expect(!panel->spectrumGrabPeaks());
    juce::AudioBuffer<float> audio(2,257);juce::MidiBuffer midi;unsigned clock=0;
    auto feed=[&]{
        for(int b=0;b<8;++b){
            for(int i=0;i<257;++i){
                const auto t=double(clock++)/48000.;
                const auto x=float(.2*std::sin(6.283185307179586*750.*t)+.07*std::sin(6.283185307179586*6000.*t));
                audio.setSample(0,i,x);audio.setSample(1,i,-x);
            }
            p->processBlock(audio,midi);
        }
        panel->refreshNow();
    };
    bool frozen=false;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(6);
    while(!frozen&&std::chrono::steady_clock::now()<deadline){
        feed();if(panel->hasProgrammeSpectrum())frozen=panel->beginSpectrumGrab();
        if(!frozen)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    expect(frozen);if(!frozen)return;
    const auto* peaks=panel->spectrumGrabPeaks();expect(peaks&&peaks->count>0);if(!peaks||!peaks->count)return;
    const double peakHz=peaks->points[0].hz;expectWithinAbsoluteError(peakHz,750.,6.);
    feed();expect(panel->spectrumGrabPeaks()&&panel->spectrumGrabPeaks()->points[0].hz==peakHz);
    expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(before));
    expect(!p->parameterHistory.canUndo());
    expect(!panel->grabSpectrumPeak(peaks->count));
    expect(panel->grabSpectrumPeak(0));expect(!panel->spectrumGrabPeaks());
    expect(captureEQPreset(p->apvts,after));expectEquals(after.controls.base.bands[0][enabled],1.f);
    expectEquals(after.controls.base.bands[0][shape],0.f);expectEquals(after.controls.base.bands[0][gain],0.f);
    expectWithinAbsoluteError(double(after.controls.base.bands[0][synthcat::eq::hz]),peakHz,.02);
    expectEquals(p->getLatencySamples(),latency);
    auto neutral=after;neutral.controls.base.bands[0]=before.controls.base.bands[0];expectEquals(encodeEQPreset(neutral),encodeEQPreset(before));
    expect(e->replayEdit(false));expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(before));
    expect(e->replayEdit(true));expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(after));
    begin("Cancel frozen view without editing parameters");
    expect(panel->beginSpectrumGrab());expect(panel->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));expect(!panel->spectrumGrabPeaks());
    expect(panel->beginSpectrumGrab());view->setSelectedId(1,juce::sendNotificationSync);expect(!panel->spectrumGrabPeaks());expect(!panel->beginSpectrumGrab());
    expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(after));
    begin("Relative peak drag commits exactly one history operation");
    view->setSelectedId(3,juce::sendNotificationSync);
    const auto nextDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(6);
    frozen=false;
    while(!frozen&&std::chrono::steady_clock::now()<nextDeadline){
        feed();if(panel->hasProgrammeSpectrum())frozen=panel->beginSpectrumGrab();
        if(!frozen)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    expect(frozen);if(!frozen)return;
    expect(panel->setVerticalRange(12.));
    expect(panel->beginSpectrumPeakDrag(0));
    const auto dy=double(panel->graphBounds().getHeight())*.25;
    expect(panel->updateSpectrumPeakDrag(dy*.5));
    expect(panel->updateSpectrumPeakDrag(dy));
    expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(after));
    expect(panel->finishSpectrumPeakDrag(dy));
    EQPresetState dragged;expect(captureEQPreset(p->apvts,dragged));
    expectEquals(dragged.controls.base.bands[1][enabled],1.f);
    expectEquals(dragged.controls.base.bands[1][shape],0.f);
    expectWithinAbsoluteError(dragged.controls.base.bands[1][gain],-6.f,.001f);
    auto unchanged=dragged;unchanged.controls.base.bands[1]=after.controls.base.bands[1];expectEquals(encodeEQPreset(unchanged),encodeEQPreset(after));
    expect(e->replayEdit(false));expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(after));
    expect(e->replayEdit(true));expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(dragged));
    begin("Escape and stale EQ state cancel a pending drag");
    expect(panel->beginSpectrumGrab());expect(panel->beginSpectrumPeakDrag(0));expect(panel->updateSpectrumPeakDrag(dy));
    expect(panel->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)));expect(!panel->finishSpectrumPeakDrag(dy));
    expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(dragged));
    expect(panel->beginSpectrumGrab());expect(panel->beginSpectrumPeakDrag(0));
    auto* existing=p->apvts.getParameter(bandParameterId(0,gain));expect(existing!=nullptr);if(!existing)return;
    existing->setValueNotifyingHost(existing->convertTo0to1(-2.f));
    EQPresetState external;expect(captureEQPreset(p->apvts,external));
    expect(!panel->finishSpectrumPeakDrag(dy));expect(!panel->spectrumGrabPeaks());
    expect(captureEQPreset(p->apvts,restored));expectEquals(encodeEQPreset(restored),encodeEQPreset(external));
    expectEquals(p->getLatencySamples(),latency);
    editor.reset();p->releaseResources();
}
};static FineQSpectrumGrabTests instance;
}
