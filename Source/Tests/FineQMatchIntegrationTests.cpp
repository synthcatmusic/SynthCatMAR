#include "PluginEditor.h"
#include "SynthCatTest.h"
#include "GUI/Modules/FineQMatchSession.h"
#include "Presets/EQPresetState.h"
#include <chrono>
#include <cstdlib>
#include <thread>

namespace {
class FineQMatchIntegrationTests final:public synthcat::test::SynthCatTest {
public:FineQMatchIntegrationTests():SynthCatTest("FineQ: Match and measured Auto Gain integration"){}
void runTest() override {
    namespace eq=synthcat::eq;
    namespace fq=synthcat::gui::fineq;
    using P=SynthCatProcessor;using M=P::ExperimentalMultiband;using B=P::MatchCapture;
    using G=eq::EQAutoGain;
    auto p=std::make_unique<P>(M::disabled,false,false,true,1);
    eq::EQPresetState initial;initial.controls.base.bands[0][eq::gain]=-2.f;initial.autoGainDb=.75f;
    begin("Match panel opens and closes at supported sizes without writing state");
    expect(p->applyEQPreset(initial).wasOk());
    p->setRateAndBufferSizeDetails(48000.,257);p->prepareToPlay(48000.,257);
    auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());
    auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
    e->setEQVisible(true);
    auto* panel=dynamic_cast<synthcat::gui::EQPanel*>(e->findChildWithID("eq_panel"));expect(panel!=nullptr);if(!panel)return;
    auto* overlay=panel->findChildWithID("eq_match_panel");auto* toggle=panel->findChildWithID("eq_match_toggle");
    expect(overlay&&toggle);if(!overlay||!toggle)return;
    eq::EQPresetState before,after,actual;expect(eq::captureEQPreset(p->apvts,before));
    const auto pdc=p->getLatencySamples();
    for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){
        e->setSize(size.x,size.y);panel->setMatchVisible(true);
        expect(overlay->isVisible()&&!overlay->getBounds().isEmpty()&&panel->getLocalBounds().contains(overlay->getBounds()));
        expect(!overlay->getBounds().intersects(toggle->getBounds()));
        for(const auto* id:{"eq_match_capture_source","eq_match_capture_reference","eq_match_strength","eq_match_duration","eq_match_band_limit","eq_match_reference_input","eq_match_calculate","eq_match_apply","eq_match_cancel","eq_match_measure_gain","eq_match_apply_gain","eq_match_reset_gain",eq::hostAutoGainId,"eq_match_close"}){
            auto* c=overlay->findChildWithID(id);expect(c&&c->isVisible()&&!c->getBounds().isEmpty()&&overlay->getLocalBounds().contains(c->getBounds()),id);
        }
        if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){
            juce::File folder{juce::String(dir)};folder.createDirectory();
            auto file=folder.getChildFile("editor_eq_match_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");
            file.deleteFile();auto image=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
            if(auto stream=file.createOutputStream())expect(juce::PNGImageFormat().writeImageToStream(image,*stream));
            else expect(false,"Cannot write EQ Match screenshot");
        }
        panel->setMatchVisible(false);expect(!overlay->isVisible());
    }
    expect(eq::captureEQPreset(p->apvts,actual));expectEquals(eq::encodeEQPreset(actual),eq::encodeEQPreset(before));
    expectEquals(p->getLatencySamples(),pdc);
    begin("Capture actual raw processor input and fit an independent reference");
    juce::AudioBuffer<float> audio(2,257);juce::MidiBuffer midi;
    eq::Coeff coeff;expect(eq::design(48000.,{eq::Shape::bell,1000.,6.,1.,1.},coeff));
    B::Snapshot capture;
    auto take=[&](B::Slot slot,bool filtered){
        const auto token=p->requestMatchCapture(slot,B::Input::main,1);
        if(!token)return false;
        eq::Section filter;if(!filter.set(coeff))return false;
        std::uint32_t seed=1234567;
        for(int block=0;block<200;++block){
            for(int i=0;i<257;++i){
                seed=1664525u*seed+1013904223u;
                const double x=.08*(2.*double(seed)/4294967296.-1.);
                const auto y=float(filtered?filter.process(x):x);
                audio.setSample(0,i,y);audio.setSample(1,i,-y);
            }
            p->processBlock(audio,midi);
        }
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(std::chrono::steady_clock::now()<deadline){
            p->readMatchCapture(capture);const auto& t=capture.takes[unsigned(slot)];
            if(t.token==token&&t.status==B::Status::complete)return true;
            if(t.token==token&&t.status==B::Status::invalid)return false;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    };
    const bool captured=take(B::Slot::source,false)&&take(B::Slot::reference,true);
    expect(captured);if(!captured)return;
    fq::MatchRequest request;const auto prepared=p->prepareMatchRequest(1.,8,request);expect(prepared.wasOk(),prepared.getErrorMessage());if(prepared.failed())return;
    const auto proposal=fq::calculateMatch(request);expect(proposal.result==fq::Result::ok&&proposal.added.any());if(proposal.result!=fq::Result::ok||proposal.added.none())return;
    expect(proposal.fit.rms<proposal.fit.initialRms);expect(!proposal.added.test(0));
    expect(eq::captureEQPreset(p->apvts,actual));expectEquals(eq::encodeEQPreset(actual),eq::encodeEQPreset(before));
    begin("Apply Match as one undoable edit, preserving existing gain and PDC");
    const auto applied=p->applyMatchProposal(proposal);expect(applied.wasOk(),applied.getErrorMessage());if(applied.failed())return;
    expect(eq::captureEQPreset(p->apvts,after));expectEquals(after.autoGainDb,before.autoGainDb);
    expect(after.controls.base.bands[0]==before.controls.base.bands[0]);expectEquals(p->getLatencySamples(),pdc);
    expect(p->applyMatchProposal(proposal).failed());
    expect(e->replayEdit(false));expect(eq::captureEQPreset(p->apvts,actual));expectEquals(eq::encodeEQPreset(actual),eq::encodeEQPreset(before));
    expect(e->replayEdit(true));expect(eq::captureEQPreset(p->apvts,actual));expectEquals(eq::encodeEQPreset(actual),eq::encodeEQPreset(after));
    editor.reset();p->releaseResources();

    begin("Measure actual +6 dB EQ response, apply -6 dB, reject offline calibration");
    eq::EQPresetState tone;tone.controls.base.bands[0][eq::enabled]=1.f;tone.controls.base.bands[0][eq::gain]=6.f;
    expect(p->applyEQPreset(tone).wasOk());p->prepareToPlay(48000.,257);
    const auto retained=p->getLatencySamples();
    std::uint64_t clock=0;
    auto block=[&]{
        for(int i=0;i<257;++i){const float x=float(.05*std::sin(6.283185307179586*1000.*double(clock++)/48000.));audio.setSample(0,i,x);audio.setSample(1,i,x);}
        p->processBlock(audio,midi);
    };
    for(int i=0;i<100;++i)block();
    const auto token=p->requestEQAutoGain();expect(token!=0);if(!token)return;
    G::Result measurement;
    for(int i=0;i<700;++i){block();p->readEQAutoGain(measurement);if(measurement.token==token&&(measurement.status==G::Status::complete||measurement.status==G::Status::invalid))break;}
    expect(measurement.token==token&&measurement.status==G::Status::complete);
    expectWithinAbsoluteError(measurement.db,-6.,.15);
    expect(p->applyMeasuredEQAutoGain(token));expectWithinAbsoluteError(p->getEQAutoGainDb(),-6.f,.15f);
    expectEquals(p->getLatencySamples(),retained);
    p->setNonRealtime(true);const auto offline=p->requestEQAutoGain();expect(offline!=0);block();
    G::Result rejected;expect(p->readEQAutoGain(rejected)&&rejected.token==offline&&rejected.status==G::Status::invalid);
    expect(!p->applyMeasuredEQAutoGain(offline));p->setNonRealtime(false);
    p->releaseResources();
}
};static FineQMatchIntegrationTests instance;
}
