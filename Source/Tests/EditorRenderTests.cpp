#include <cstdlib>
#include <chrono>
#include <thread>
#include <memory>
#include <set>

#include "EbuCases.h"
#include "PluginEditor.h"
#include "DSP/Limiter/LimiterPresets.h"
#include "PluginProcessor.h"
#include "SynthCatTest.h"

/** Renders the real editor off-screen (software renderer, no display needed) and checks that it is not blank.
    Set SYNTHCAT_SCREENSHOT_DIR to also save PNGs for visual inspection. */
class EditorRenderTests final : public synthcat::test::SynthCatTest
{
public:
    EditorRenderTests() : SynthCatTest ("Phase 3: editor renders off-screen") {}

    void runTest() override
    {
        begin ("Editor with live meter data renders non-blank content at several sizes");

        SynthCatProcessor proc;
        proc.setRateAndBufferSizeDetails (48000.0, 480);
        proc.prepareToPlay (48000.0, 480);

        // a programme-like signal: quiet, loud (with an inter-sample over and a clipped run), quiet
        auto a = synthcat::test::ebu::makeAudio();
        synthcat::test::ebu::appendTone (a, 6.0, -30.0, 220.0);
        synthcat::test::ebu::appendTone (a, 8.0, -14.0, 1000.0);
        synthcat::test::ebu::appendTone (a, 6.0, -23.0, 3000.0);
        for (int i = 60000; i < 60010; ++i) { a.left[(size_t) i] = 1.0f; a.right[(size_t) i] = 1.0f; }
        juce::AudioBuffer<float> buf (2, a.size());
        for (int i = 0; i < a.size(); ++i) { buf.setSample (0, i, a.left[(size_t) i]); buf.setSample (1, i, a.right[(size_t) i]); }
        juce::MidiBuffer midi;
        for (int pos = 0; pos < buf.getNumSamples(); pos += 480)
        {
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, std::min (480, buf.getNumSamples() - pos));
            proc.processBlock (view, midi);
        }

        const char* dir = std::getenv ("SYNTHCAT_SCREENSHOT_DIR");

        for (auto size : { juce::Point<int> (1000, 580), juce::Point<int> (880, 560), juce::Point<int> (1400, 800) })
        {
            std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
            expect (editor != nullptr);
            if (editor == nullptr) return;

            editor->setSize (size.x, size.y);
            if (auto* e = dynamic_cast<SynthCatEditor*> (editor.get()))
                e->refreshMetersNow();

            auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 1.0f);
            expectEquals (image.getWidth(), size.x);
            expectEquals (image.getHeight(), size.y);

            std::set<juce::uint32> colours;
            int cyanish = 0, redish = 0;
            for (int y = 0; y < image.getHeight(); y += 3)
                for (int x = 0; x < image.getWidth(); x += 3)
                {
                    const auto c = image.getPixelAt (x, y);
                    colours.insert (c.getARGB() & 0xfffcfcfcu);
                    if (c.getBlue() > 180 && c.getGreen() > 150 && c.getRed() < 90) ++cyanish;
                    if (c.getRed() > 200 && c.getGreen() < 90 && c.getBlue() < 90) ++redish;
                }
            const juce::String tag = juce::String (size.x) + "x" + juce::String (size.y);
            expect (colours.size() > 80, tag + ": too few distinct colours (" + juce::String ((int) colours.size()) + ") - blank render?");
            expect (cyanish > 20, tag + ": no cyan accent pixels found");
            logMessage ("  " + tag + ": " + juce::String ((int) colours.size()) + " colours, " + juce::String (cyanish) + " cyan px, " + juce::String (redish) + " red px");

            if (dir != nullptr)
            {
                const juce::File out = juce::File (juce::String (dir));
                out.createDirectory();
                auto file = out.getChildFile ("editor_" + tag + ".png");
                file.deleteFile();
                if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                    juce::PNGImageFormat().writeImageToStream (image, *stream);
            }
        }
        begin ("Spectrum view receives actual processor frame and renders");
        proc.releaseResources();
        proc.prepareToPlay (48000.0, 480);
        juce::AudioBuffer<float> tone (2, 4096);
        for (int i = 0; i < tone.getNumSamples(); ++i)
        {
            const auto x = static_cast<float> (0.5 * std::sin (2.0 * synthcat::dsp::SpectrumAnalysis::pi * static_cast<double> (i%16)/16.0));
            tone.setSample (0, i, x); tone.setSample (1, i, -x);
        }
        for (int pos = 0; pos < tone.getNumSamples(); pos += 480)
        {
            juce::AudioBuffer<float> view (tone.getArrayOfWritePointers(), 2, pos, std::min (480, tone.getNumSamples()-pos));
            proc.processBlock (view, midi);
        }
        std::unique_ptr<juce::AudioProcessorEditor> editor (proc.createEditor());
        auto* e = dynamic_cast<SynthCatEditor*> (editor.get());
        expect (e != nullptr);
        if (e == nullptr) return;
        e->setSize (1000, 580);
        e->setAnalysisVisible (true);
        const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds (5);
        while (!e->analysisHasLiveFrame() && std::chrono::steady_clock::now() < deadline)
        {
            e->refreshMetersNow();
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        expect (e->analysisHasLiveFrame(), "spectrum must receive real frame");
        auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        expectEquals (image.getWidth(), 1000);
        expectEquals (image.getHeight(), 580);
        if (dir != nullptr)
        {
            const juce::File out { juce::String (dir) };
            out.createDirectory();
            auto file = out.getChildFile ("editor_spectrum_1000x580.png");
            file.deleteFile();
            if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                juce::PNGImageFormat().writeImageToStream (image, *stream);
        }
        begin ("Stereo vectorscope receives actual antiphase frame and renders");
        e->setStereoViewVisible (true);
        e->setSize (880, 560);
        e->refreshMetersNow();
        expect (e->analysisHasLiveFrame(), "scope uses live processor snapshot");
        auto scopeImage = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        expectEquals (scopeImage.getWidth(), 880);
        expectEquals (scopeImage.getHeight(), 560);
        if (dir != nullptr)
        {
            const juce::File out { juce::String (dir) };
            auto file = out.getChildFile ("editor_vectorscope_880x560.png");
            file.deleteFile();
            if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                juce::PNGImageFormat().writeImageToStream (scopeImage, *stream);
        }
        e->setStereoViewVisible (false);
        e->setAnalysisVisible (false);
        begin ("Saturation view: real APVTS controls, bounds and offscreen rendering");
        e->setSaturationVisible (true);
        e->setSize (880, 560);
        auto* panel = e->findChildWithID ("saturation_panel");
        expect (panel != nullptr && panel->isVisible());
        if (panel == nullptr) return;
        auto* satPanel = dynamic_cast<synthcat::gui::SaturationPanel*> (panel);
        expect (satPanel != nullptr);
        if (satPanel == nullptr) return;
        expect (satPanel->previewTimerIntervalMs() > 0 && satPanel->previewTimerIntervalMs() <= 17,
                "Saturation has its own nominal 60 Hz refresh schedule");
        namespace pid = synthcat::params::id;
        auto* drive = dynamic_cast<juce::Slider*> (panel->findChildWithID (pid::saturationDrive));
        auto* mix = dynamic_cast<juce::Slider*> (panel->findChildWithID (pid::saturationMix));
        auto* model = dynamic_cast<juce::ComboBox*> (panel->findChildWithID (pid::saturationModel));
        auto* factor = dynamic_cast<juce::ComboBox*> (panel->findChildWithID (pid::saturationFactor));
        auto* bypass = dynamic_cast<juce::ToggleButton*> (panel->findChildWithID (pid::saturationBypass));
        auto* autoGain = dynamic_cast<juce::ToggleButton*> (panel->findChildWithID (pid::saturationAutoGain));
        expect (autoGain != nullptr);
        if (autoGain == nullptr) return;
        autoGain->setToggleState (true, juce::sendNotificationSync);
        expectEquals (proc.apvts.getRawParameterValue (pid::saturationAutoGain)->load(), 1.f);
        expect (drive != nullptr && mix != nullptr && model != nullptr && factor != nullptr && bypass != nullptr);
        if (drive == nullptr || mix == nullptr || model == nullptr || factor == nullptr || bypass == nullptr) return;
        for (auto* id : {pid::saturationDrive, pid::saturationMix, pid::saturationCharacter,
                         pid::saturationIntensity, pid::saturationOutput, pid::saturationModel,
                         pid::saturationFactor, pid::saturationBypass, pid::saturationAutoGain})
        {
            auto* control = panel->findChildWithID (id);
            expect (control != nullptr && control->isVisible() && !control->getBounds().isEmpty()
                    && panel->getLocalBounds().contains (control->getBounds()), juce::String (id));
        }
        drive->setValue (12, juce::sendNotificationSync);
        mix->setValue (55, juce::sendNotificationSync);
        model->setSelectedId (3, juce::sendNotificationSync);
        factor->setSelectedId (2, juce::sendNotificationSync);
        bypass->setToggleState (false, juce::sendNotificationSync);
        expectWithinAbsoluteError (proc.apvts.getRawParameterValue (pid::saturationDrive)->load(), 12.f, .001f);
        expectWithinAbsoluteError (proc.apvts.getRawParameterValue (pid::saturationMix)->load(), 55.f, .001f);
        expectEquals (proc.apvts.getRawParameterValue (pid::saturationModel)->load(), 2.f);
        expectEquals (proc.apvts.getRawParameterValue (pid::saturationFactor)->load(), 1.f);
        expectEquals (proc.apvts.getRawParameterValue (pid::saturationBypass)->load(), 0.f);
        e->refreshMetersNow();
        auto* factorStatus = dynamic_cast<juce::Label*> (panel->findChildWithID ("saturation_factor_status"));
        expect (factorStatus != nullptr && factorStatus->getText().contains ("ACTIVE 2x / TARGET 4x"));
        for (auto size : {juce::Point<int> (880,560), juce::Point<int> (1400,800)})
        {
            e->setSize (size.x,size.y);
            auto satImage = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
            expectEquals (satImage.getWidth(), size.x);
            expectEquals (satImage.getHeight(), size.y);
            int cyan = 0;
            const auto region = panel->getBounds();
            for (int y=region.getY();y<region.getBottom();y+=2)
                for (int x=region.getX();x<region.getRight();x+=2)
                {
                    const auto colour = satImage.getPixelAt (x,y);
                    if (colour.getBlue()>180 && colour.getGreen()>150 && colour.getRed()<90) ++cyan;
                }
            expect (cyan>20, "Saturation panel should render its curve and accents");
            if (dir != nullptr)
            {
                const juce::File out { juce::String (dir) }; out.createDirectory();
                auto file = out.getChildFile ("editor_saturation_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");
                file.deleteFile();
                if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                    juce::PNGImageFormat().writeImageToStream (satImage, *stream);
            }
        }
        e->setSaturationVisible (false);
        expect (!panel->isVisible());
        expectEquals (satPanel->previewTimerIntervalMs(), 0, "Hidden saturation tab stops its timer");
        e->setSaturationVisible (true);
        expect (satPanel->previewTimerIntervalMs() > 0);
        e->setSaturationVisible (false);
        e->setAnalysisVisible (true);
        expect (!panel->isVisible());
        e->setAnalysisVisible (false);

        begin ("Limiter controls, routing labels, APVTS and offscreen lifecycle");
        e->setLimiterVisible (true);
        auto* lim = dynamic_cast<synthcat::gui::LimiterPanel*> (e->findChildWithID ("limiter_panel"));
        expect (lim != nullptr && lim->isVisible());
        if (lim == nullptr) return;
        expect (!panel->isVisible());
        expect (lim->refreshIntervalMs() > 0 && lim->refreshIntervalMs() <= 17);
        const std::array<const char*,6> limiterIds{pid::outputGain,pid::limiterDrive,pid::limiterCeiling,
            pid::limiterLookahead,pid::limiterRelease,pid::limiterStereoLink};
        const std::array<float,6> values{3.f,9.f,-4.f,10.5f,300.f,65.f};
        for (std::size_t i=0;i<limiterIds.size();++i)
        {
            auto* slider=dynamic_cast<juce::Slider*>(lim->findChildWithID(limiterIds[i]));
            expect(slider!=nullptr);
            if(slider==nullptr)continue;
            slider->setValue(values[i],juce::sendNotificationSync);
            expectWithinAbsoluteError(proc.apvts.getRawParameterValue(limiterIds[i])->load(),values[i],.001f);
        }
        auto* trimBox=e->findChildWithID("limiter_output_trim_knob");
        expect(trimBox!=nullptr);
        if(trimBox!=nullptr)
            if(auto* trim=dynamic_cast<juce::Slider*>(trimBox->findChildWithID(pid::limiterOutputTrim)))
            {
                trim->setValue(-5.f,juce::sendNotificationSync);
                expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::limiterOutputTrim)->load(),-5.f,.001f);
                expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::outputGain)->load(),3.f,.001f);
            }
            else expect(false,"missing trim slider");
        auto* lb=dynamic_cast<juce::ToggleButton*>(lim->findChildWithID(pid::limiterBypass));
        expect(lb!=nullptr);
        if(lb!=nullptr){lb->setToggleState(false,juce::sendNotificationSync);expectEquals(proc.apvts.getRawParameterValue(pid::limiterBypass)->load(),0.f);}
        for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1400,800)})
        {
            e->setSize(size.x,size.y);
            for(auto* id:limiterIds)
            {
                auto* ctrl=lim->findChildWithID(id);
                expect(ctrl!=nullptr&&ctrl->isVisible()&&!ctrl->getBounds().isEmpty()
                       &&lim->getLocalBounds().contains(ctrl->getBounds()),juce::String(id));
            }
            e->refreshMetersNow();
            auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
            expectEquals(im.getWidth(),size.x);expectEquals(im.getHeight(),size.y);
            if(dir!=nullptr)
            {
                const juce::File out{juce::String(dir)};out.createDirectory();
                auto file=out.getChildFile("editor_limiter_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");
                file.deleteFile();
                if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))
                    juce::PNGImageFormat().writeImageToStream(im,*stream);
            }
        }
        begin ("Limiter live history, freeze, time scale and actual audio");
        auto* scale=dynamic_cast<juce::ComboBox*>(lim->findChildWithID("limiter_history_scale"));
        auto* freezeControl=lim->findChildWithID("limiter_history_freeze");
        expect(scale!=nullptr&&freezeControl!=nullptr);
        juce::AudioBuffer<float> signal(2,8192);
        auto renderLimiter=[&]{
            for(int ch=0;ch<2;++ch)
                for(int i=0;i<signal.getNumSamples();++i)
                    signal.setSample(ch,i,static_cast<float>(.9*std::sin(.1*i)));
            proc.processBlock(signal,midi);
            e->refreshMetersNow();
        };
        renderLimiter();renderLimiter();
        expect(lim->displayedColumns()>0&&lim->displayedHistoryEnd()>0);
        const auto liveEnd=lim->displayedHistoryEnd();
        lim->setHistoryFrozen(true);
        expect(lim->isHistoryFrozen()&&lim->displayedHistoryEnd()==liveEnd);
        renderLimiter();
        expect(lim->displayedHistoryEnd()==liveEnd,"frozen graph must not advance with audio");
        if(scale!=nullptr)
            for(int s:{1,3,10})
            {
                scale->setSelectedId(s,juce::sendNotificationSync);
                expect(lim->displayedColumns()>0&&lim->displayedHistoryEnd()==liveEnd);
            }
        lim->setHistoryFrozen(false);
        expect(!lim->isHistoryFrozen()&&lim->displayedHistoryEnd()>liveEnd);
        if(scale!=nullptr)scale->setSelectedId(1,juce::sendNotificationSync);
        e->setSize(1000,580);
        auto historyImage=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
        expectEquals(historyImage.getWidth(),1000);
        expectEquals(historyImage.getHeight(),580);
        // Assert the source history contains fully wet bins with the actual
        // settled ceiling, independently of the screenshot colour test.
        auto history=std::make_unique<synthcat::dsp::LimiterHistory::Snapshot>();
        const bool gotHistory=proc.readLimiterHistory(*history);
        expect(gotHistory&&history->count>0,"real limiter history");
        unsigned wetCeilingBins=0;
        if(gotHistory)
            for(unsigned i=0;i<history->count;++i)
            {
                const auto& b=history->bins[i];
                if(b.flags==synthcat::gui::LimiterHistoryPlot::wetFlag&&
                    std::abs(b.ceilingMin-std::pow(10.f,-4.f/20.f))<.00001f&&
                    std::abs(b.ceilingMax-b.ceilingMin)<.00001f)++wetCeilingBins;
            }
        expect(wetCeilingBins>10,"aligned wet ceiling must exist in the source history");
        int pink=0,amber=0;
        auto region=lim->getBounds();
        for(int y=region.getY();y<region.getBottom();++y)
            for(int x=region.getX();x<region.getRight();++x)
            {
                auto colour=historyImage.getPixelAt(x,y);
                if(colour.getRed()>235&&colour.getGreen()>90&&colour.getGreen()<135&&colour.getBlue()>110)++pink;
                if(colour.getRed()>170&&colour.getGreen()>85&&colour.getBlue()<80)++amber;
            }
        // Keep the original strict pixel assertion: do not accept a faint
        // antialiased approximation or substitute the data-only assertion.
        expect(pink>10,"aligned ceiling must render in active history");
        expect(amber>10,"real reduction must render in history");
        if(dir!=nullptr)
        {
            const juce::File out{juce::String(dir)};out.createDirectory();
            auto file=out.getChildFile("editor_limiter_live_1000x580.png");file.deleteFile();
            if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))
                juce::PNGImageFormat().writeImageToStream(historyImage,*stream);
        }
        begin ("Factory limiter presets preserve gain staging and bypass, and reflect host changes");
        auto* presetMenu=dynamic_cast<juce::ComboBox*>(lim->findChildWithID("limiter_preset"));
        expect(presetMenu!=nullptr);
        if(presetMenu!=nullptr)
        {
            const std::array<const char*,4> responseIds{pid::limiterCeiling,pid::limiterLookahead,pid::limiterRelease,pid::limiterStereoLink};
            const std::array<const char*,6> preservedIds{pid::inputGain,pid::outputGain,pid::limiterDrive,
                pid::limiterOutputTrim,pid::limiterBypass,pid::globalBypass};
            std::array<float,6> before{};
            for(std::size_t i=0;i<before.size();++i)before[i]=proc.apvts.getRawParameterValue(preservedIds[i])->load();
            // Deterministically simulate the interval between a popup choice
            // changing the selected ID and its asynchronous onChange delivery.
            const float originalCeiling=proc.apvts.getRawParameterValue(pid::limiterCeiling)->load();
            presetMenu->setSelectedId(4,juce::dontSendNotification);
            e->refreshMetersNow();
            expectEquals(presetMenu->getSelectedId(),4,"timer must not erase a pending menu selection");
            expectEquals(proc.apvts.getRawParameterValue(pid::limiterCeiling)->load(),originalCeiling,
                         "refresh must not apply a preset");
            if(presetMenu->onChange)presetMenu->onChange();
            expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::limiterCeiling)->load(),-.3f,.001f);
            for(int id=1;id<=8;++id)
            {
                presetMenu->setSelectedId(id,juce::sendNotificationSync);
                e->refreshMetersNow();
                const auto* preset=synthcat::dsp::limiterPresetForId(id);
                expectEquals(presetMenu->getSelectedId(),id);
                for(std::size_t j=0;j<responseIds.size();++j)
                    expectWithinAbsoluteError(proc.apvts.getRawParameterValue(responseIds[j])->load(),preset->values[j],.001f);
                for(std::size_t j=0;j<before.size();++j)
                    expectEquals(proc.apvts.getRawParameterValue(preservedIds[j])->load(),before[j]);
            }
            auto* release=proc.apvts.getParameter(pid::limiterRelease);
            release->setValueNotifyingHost(release->convertTo0to1(777.f));
            e->refreshMetersNow();
            expectEquals(presetMenu->getText(),juce::String("Custom"));
            expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::limiterRelease)->load(),777.f,.001f);
            // Saved state contains actual response values, never a competing preset ID.
            presetMenu->setSelectedId(2,juce::sendNotificationSync);
            juce::MemoryBlock presetState;
            proc.getStateInformation(presetState);
            presetMenu->setSelectedId(5,juce::sendNotificationSync);
            proc.setStateInformation(presetState.getData(),static_cast<int>(presetState.getSize()));
            e->refreshMetersNow();
            expectEquals(presetMenu->getSelectedId(),2);
            expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::limiterRelease)->load(),50.f,.001f);
        }
        e->setSaturationVisible(true);
        expect(!lim->isVisible()&&lim->refreshIntervalMs()==0&&panel->isVisible());
        e->setLimiterVisible(true);
        expect(lim->isVisible()&&!panel->isVisible()&&lim->refreshIntervalMs()>0);
        e->setAnalysisVisible(true);
        expect(!lim->isVisible()&&lim->refreshIntervalMs()==0&&!panel->isVisible());
        e->setAnalysisVisible(false);
        begin ("Compressor view: real APVTS controls, live wet GR and minimum layout");
        e->setCompressorVisible(true);
        auto* comp=dynamic_cast<synthcat::gui::CompressorPanel*>(e->findChildWithID("compressor_panel"));
        expect(comp!=nullptr&&comp->isVisible()&&comp->refreshIntervalMs()>0);
        expect(!lim->isVisible()&&!panel->isVisible());
        if(comp==nullptr)return;
        const std::array<const char*,8> compIds{pid::compressorThreshold,pid::compressorRatio,pid::compressorKnee,pid::compressorMakeup,pid::compressorAttack,pid::compressorRelease,pid::compressorMix,pid::compressorStereoLink};
        const std::array<float,8> compValues{-24,4,0,0,1,100,100,100};
        for(std::size_t i=0;i<compIds.size();++i)
        {
            auto* slider=dynamic_cast<juce::Slider*>(comp->findChildWithID(compIds[i]));
            expect(slider!=nullptr);
            if(slider){slider->setValue(compValues[i],juce::sendNotificationSync);expectWithinAbsoluteError(proc.apvts.getRawParameterValue(compIds[i])->load(),compValues[i],.001f);}
        }
        if (auto* ratio=dynamic_cast<juce::Slider*>(comp->findChildWithID(pid::compressorRatio)))
        { expect(ratio->getTextFromValue(4.0)=="4:1"); expectWithinAbsoluteError(ratio->getValueFromText("4.25:1"),4.25,.001); }
        else expect(false,"Compressor ratio slider missing");
        auto* det=dynamic_cast<juce::ComboBox*>(comp->findChildWithID(pid::compressorDetector));
        auto* cb=dynamic_cast<juce::ToggleButton*>(comp->findChildWithID(pid::compressorBypass));
        expect(det!=nullptr&&cb!=nullptr);
        if(det){det->setSelectedId(2,juce::sendNotificationSync);expectEquals(proc.apvts.getRawParameterValue(pid::compressorDetector)->load(),1.f);det->setSelectedId(1,juce::sendNotificationSync);}
        if(cb){cb->setToggleState(false,juce::sendNotificationSync);expectEquals(proc.apvts.getRawParameterValue(pid::compressorBypass)->load(),0.f);}
        juce::AudioBuffer<float> compAudio(2,8192);
        for(int pass=0;pass<2;++pass)
        {
            for(int ch=0;ch<2;++ch)for(int j=0;j<compAudio.getNumSamples();++j)compAudio.setSample(ch,j,.5f);
            proc.processBlock(compAudio,midi);e->refreshMetersNow();
        }
        expect(comp->hasLiveReduction());
        synthcat::dynamics::CompressorTelemetry::Snapshot actualGr;
        expect(proc.readCompressorTelemetry(actualGr));
        expectEquals(comp->displayedReduction().leftDb,actualGr.leftDb);
        expect(actualGr.leftDb>0.f);
        expect(comp->hasLiveDetector());
        synthcat::dynamics::CompressorDetectorTelemetry::Snapshot detectorLevels;
        expect(proc.readCompressorDetectorTelemetry(detectorLevels));
        expectEquals(comp->displayedDetector().sequence,detectorLevels.sequence);
        expectEquals(comp->displayedDetector().peakDb,detectorLevels.peakDb);
        expectEquals(comp->displayedDetector().rmsDb,detectorLevels.rmsDb);
        for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)})
        {
            e->setSize(size.x,size.y);
            for(auto* key:compIds)
            {
                auto* ctrl=dynamic_cast<juce::Slider*>(comp->findChildWithID(key));
                expect(ctrl!=nullptr&&ctrl->isVisible()&&!ctrl->getBounds().isEmpty()&&comp->getLocalBounds().contains(ctrl->getBounds()),juce::String(key));
                if(ctrl){
                    const auto layout=ctrl->getLookAndFeel().getSliderLayout(*ctrl);
                    expect(juce::jmin(layout.sliderBounds.getWidth(),layout.sliderBounds.getHeight())>=30,juce::String(key)+" rotary face");
                    expect(layout.textBoxBounds.getWidth()>=44&&layout.textBoxBounds.getHeight()>=20,juce::String(key)+" value editor");
                    expect(ctrl->getLocalBounds().contains(layout.sliderBounds)&&ctrl->getLocalBounds().contains(layout.textBoxBounds));
                    expect(!layout.sliderBounds.intersects(layout.textBoxBounds));
                    expectEquals(e->getControlParameterIndex(*ctrl),proc.apvts.getParameter(key)->getParameterIndex());
                    expectWithinAbsoluteError(ctrl->getValue(),double(proc.apvts.getRawParameterValue(key)->load()),.001);
                }
            }
            auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
            expectEquals(im.getWidth(),size.x);expectEquals(im.getHeight(),size.y);
            if(dir!=nullptr)
            {
                const juce::File out{juce::String(dir)};out.createDirectory();
                auto file=out.getChildFile("editor_compressor_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");file.deleteFile();
                if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))juce::PNGImageFormat().writeImageToStream(im,*stream);
            }
        }
        begin ("Sidechain controls are automatable and remain inside the compressor panel");
        for(const auto* id:{pid::compressorScHpEnabled,pid::compressorScHpHz,pid::compressorScLpEnabled,pid::compressorScLpHz,pid::compressorAutoRelease}){
            auto* control=comp->findChildWithID(id);auto* parameter=proc.apvts.getParameter(id);
            expect(control&&parameter);
            if(control&&parameter){expect(control->isVisible()&&!control->getBounds().isEmpty()&&comp->getLocalBounds().contains(control->getBounds()));expectEquals(e->getControlParameterIndex(*control),parameter->getParameterIndex());expect(parameter->isAutomatable());}
        }
        begin ("Lookahead request control is visible at all editor sizes and not automatable");
        auto* lookaheadControl=dynamic_cast<juce::Slider*>(comp->findChildWithID(pid::compressorLookahead));
        auto* lookaheadParam=proc.apvts.getParameter(pid::compressorLookahead);
        expect(lookaheadControl&&lookaheadParam);
        if(lookaheadControl&&lookaheadParam){
            expect(!lookaheadParam->isAutomatable());expectEquals(e->getControlParameterIndex(*lookaheadControl),-1);
            const auto initial=proc.compressorLookaheadStatus();const int latency=proc.getLatencySamples();
            expect(initial.available());expectEquals(initial.samples,0);
            for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){
                e->setSize(size.x,size.y);expect(lookaheadControl->isVisible()&&!lookaheadControl->getBounds().isEmpty()&&comp->getLocalBounds().contains(lookaheadControl->getBounds()));
                for(auto* key:compIds)if(auto* other=comp->findChildWithID(key))expect(!lookaheadControl->getBounds().intersects(other->getBounds()));
            }
            lookaheadControl->setValue(10.,juce::sendNotificationSync);comp->refreshNow();
            expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::compressorLookahead)->load(),10.f,.001f);
            expect(proc.compressorLookaheadStatus().pending(10.));expectEquals(proc.getLatencySamples(),latency);
            lookaheadControl->setValue(0.,juce::sendNotificationSync);comp->refreshNow();
            expect(!proc.compressorLookaheadStatus().pending(0.));
        }
        begin ("Compressor style is automatable and the requested transfer follows all five choices");
        auto* styleControl=dynamic_cast<juce::ComboBox*>(comp->findChildWithID(pid::compressorStyle));
        auto* styleParam=proc.apvts.getParameter(pid::compressorStyle);
        expect(styleControl&&styleParam);
        if(styleControl&&styleParam){
            expect(styleParam->isAutomatable());expectEquals(e->getControlParameterIndex(*styleControl),styleParam->getParameterIndex());
            expectEquals(styleControl->getNumItems(),5);
            for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){
                e->setSize(size.x,size.y);expect(styleControl->isVisible()&&!styleControl->getBounds().isEmpty()&&comp->getLocalBounds().contains(styleControl->getBounds()));
                for(const auto* key:{pid::compressorBypass,pid::compressorDetector,pid::compressorDetectorSource,"compressor_preset"})
                    if(auto* other=comp->findChildWithID(key))expect(!styleControl->getBounds().intersects(other->getBounds()));
            }
            const auto latency=proc.getLatencySamples();
            for(int i=0;i<5;++i){
                styleControl->setSelectedId(i+1,juce::sendNotificationSync);comp->refreshNow();
                expectEquals(proc.apvts.getRawParameterValue(pid::compressorStyle)->load(),float(i));
                const double gr=i==2?7.2:i==4?81./17.:9.;
                expectWithinAbsoluteError(comp->displayedTransfer(-12.).wetDb,-12.-gr,.001);
                expectEquals(proc.getLatencySamples(),latency);
            }
            styleParam->setValueNotifyingHost(styleParam->convertTo0to1(0.f));comp->refreshNow();
            expectWithinAbsoluteError(comp->displayedTransfer(-12.).wetDb,-21.,.001);
        }
        begin ("Compressor transfer follows requested Makeup and Mix without altering audio parameters");
        auto* makeupControl=dynamic_cast<juce::Slider*>(comp->findChildWithID(pid::compressorMakeup));
        auto* mixControl=dynamic_cast<juce::Slider*>(comp->findChildWithID(pid::compressorMix));
        expect(makeupControl&&mixControl);
        if(makeupControl&&mixControl){
            comp->refreshNow();
            auto point=comp->displayedTransfer(-12.);
            expectWithinAbsoluteError(point.wetDb,-21.,.001);
            expectWithinAbsoluteError(point.mixedDb,-21.,.001);
            makeupControl->setValue(6.,juce::sendNotificationSync);
            mixControl->setValue(50.,juce::sendNotificationSync);
            comp->refreshNow();point=comp->displayedTransfer(-12.);
            expectWithinAbsoluteError(point.wetDb,-21.,.001);
            expectWithinAbsoluteError(point.mixedDb,-12.+20.*std::log10(.5+.5*std::pow(10.,-3./20.)),.001);
            mixControl->setValue(0.,juce::sendNotificationSync);comp->refreshNow();
            expectWithinAbsoluteError(comp->displayedTransfer(-12.).mixedDb,-12.,.001);
            makeupControl->setValue(0.,juce::sendNotificationSync);
            mixControl->setValue(100.,juce::sendNotificationSync);comp->refreshNow();
            expectWithinAbsoluteError(comp->displayedTransfer(-12.).mixedDb,-21.,.001);
        }
        begin ("Compressor history: real signal, view switch and offscreen rendering");
        auto* historyView=dynamic_cast<juce::TextButton*>(comp->findChildWithID("compressor_history_view"));
        expect(historyView!=nullptr);
        if(historyView&&historyView->onClick)
        {
            historyView->onClick();expectEquals(historyView->getButtonText(),juce::String("CURVE"));
            for(int block=0;block<32;++block)
            {
                for(int j=0;j<compAudio.getNumSamples();++j)
                {
                    const double time=(block*compAudio.getNumSamples()+j)/48000.;
                    const float sample=static_cast<float>((.45+.35*std::sin(6.283185307179586*time*.8))*std::sin(6.283185307179586*time*220.));
                    compAudio.setSample(0,j,sample);compAudio.setSample(1,j,.6f*sample);
                }
                proc.processBlock(compAudio,midi);e->refreshMetersNow();
            }
            synthcat::dynamics::CompressorHistory::Snapshot h;
            expect(proc.readCompressorHistory(h)&&h.count==synthcat::dynamics::CompressorHistory::capacity);
            expect(comp->hasLiveReduction());
            for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1400,800)})
            {
                e->setSize(size.x,size.y);
                expect(comp->getLocalBounds().contains(historyView->getBounds()));
                auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
                expect(im.isValid()&&im.getWidth()==size.x&&im.getHeight()==size.y);
                if(dir!=nullptr)
                {
                    const juce::File out{juce::String(dir)};out.createDirectory();
                    auto file=out.getChildFile("editor_compressor_history_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");file.deleteFile();
                    if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))juce::PNGImageFormat().writeImageToStream(im,*stream);
                }
            }
            historyView->onClick();expectEquals(historyView->getButtonText(),juce::String("HISTORY"));
        }
        begin ("Compressor factory presets: response only, custom reflection and saved state");
        auto* preset=dynamic_cast<juce::ComboBox*>(comp->findChildWithID("compressor_preset"));
        expect(preset!=nullptr);
        if(preset)
        {
            constexpr std::array<const char*,7> response{pid::compressorThreshold,pid::compressorRatio,pid::compressorKnee,pid::compressorAttack,pid::compressorRelease,pid::compressorMix,pid::compressorDetector};
            auto* autoRelease=dynamic_cast<juce::ToggleButton*>(comp->findChildWithID(pid::compressorAutoRelease));
            expect(autoRelease!=nullptr);if(autoRelease)autoRelease->setToggleState(true,juce::sendNotificationSync);
            expectEquals(proc.apvts.getRawParameterValue(pid::compressorAutoRelease)->load(),1.f);
            if(styleControl)styleControl->setSelectedId(3,juce::sendNotificationSync);
            constexpr std::array<const char*,5> preserved{pid::compressorMakeup,pid::compressorStereoLink,pid::compressorBypass,pid::compressorAutoRelease,pid::compressorStyle};
            std::array<float,5> before{};
            for(std::size_t j=0;j<before.size();++j)before[j]=proc.apvts.getRawParameterValue(preserved[j])->load();
            for(int id=1;id<=6;++id)
            {
                preset->setSelectedId(id,juce::sendNotificationSync);e->refreshMetersNow();
                expectEquals(preset->getSelectedId(),id);
                const auto* presetValues=synthcat::dynamics::compressorPresetForId(id);
                for(std::size_t j=0;j<response.size();++j)
                    expectWithinAbsoluteError(proc.apvts.getRawParameterValue(response[j])->load(),presetValues->values[j],.001f);
                for(std::size_t j=0;j<before.size();++j)
                    expectEquals(proc.apvts.getRawParameterValue(preserved[j])->load(),before[j]);
            }
            juce::MemoryBlock saved;proc.getStateInformation(saved);
            auto* threshold=proc.apvts.getParameter(pid::compressorThreshold);
            threshold->setValueNotifyingHost(threshold->convertTo0to1(-31.f));e->refreshMetersNow();
            expectEquals(preset->getText(),juce::String("Custom"));
            proc.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));e->refreshMetersNow();
            expectEquals(preset->getSelectedId(),6);
            if(autoRelease)autoRelease->setToggleState(false,juce::sendNotificationSync);
            if(styleControl)styleControl->setSelectedId(1,juce::sendNotificationSync);
        }
        begin ("Style-specific factory presets, exact match and preview cache invalidation");
        if(preset&&styleControl){
            expectEquals(preset->getNumItems(),int(synthcat::dynamics::compressorPresets.size())+1);
            constexpr std::array<const char*,7> response{pid::compressorThreshold,pid::compressorRatio,pid::compressorKnee,pid::compressorAttack,pid::compressorRelease,pid::compressorMix,pid::compressorDetector};
            constexpr std::array<const char*,10> preserved{pid::compressorMakeup,pid::compressorStereoLink,pid::compressorBypass,pid::compressorAutoRelease,pid::compressorDetectorSource,pid::compressorScHpEnabled,pid::compressorScHpHz,pid::compressorScLpEnabled,pid::compressorScLpHz,pid::compressorLookahead};
            std::array<float,preserved.size()> before{};
            for(std::size_t j=0;j<before.size();++j)before[j]=proc.apvts.getRawParameterValue(preserved[j])->load();
            const auto latency=proc.getLatencySamples();
            for(int id=7;id<=int(synthcat::dynamics::compressorPresets.size());++id){
                preset->setSelectedId(id,juce::sendNotificationSync);comp->refreshNow();
                const auto* expected=synthcat::dynamics::compressorPresetForId(id);
                expectEquals(preset->getSelectedId(),id);expectEquals(styleControl->getSelectedId(),expected->style+1);
                for(std::size_t j=0;j<response.size();++j)
                    expectWithinAbsoluteError(proc.apvts.getRawParameterValue(response[j])->load(),expected->values[j],.001f);
                for(std::size_t j=0;j<before.size();++j)expectEquals(proc.apvts.getRawParameterValue(preserved[j])->load(),before[j]);
                expectEquals(proc.getLatencySamples(),latency);
            }
            juce::MemoryBlock saved;proc.getStateInformation(saved);
            styleControl->setSelectedId(1,juce::sendNotificationSync);comp->refreshNow();
            expectEquals(preset->getText(),juce::String("Custom"));
            proc.setStateInformation(saved.getData(),int(saved.getSize()));comp->refreshNow();
            expectEquals(preset->getSelectedId(),21);
            auto first=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
            const auto transferRevision=comp->curvePreviewRevision(),scRevision=comp->sidechainPreviewRevision();
            comp->refreshNow();auto second=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
            expect(first.isValid()&&second.isValid());
            expect(comp->curvePreviewRevision()==transferRevision&&comp->sidechainPreviewRevision()==scRevision);
            styleControl->setSelectedId(1,juce::sendNotificationSync);comp->refreshNow();
            expect(comp->curvePreviewRevision()==transferRevision+1);
            preset->setSelectedId(6,juce::sendNotificationSync);comp->refreshNow();
        }
        begin ("Compressor history freeze and time scale are display-only");
        auto* freeze=dynamic_cast<juce::TextButton*>(comp->findChildWithID("compressor_history_freeze"));
        auto* compScale=dynamic_cast<juce::ComboBox*>(comp->findChildWithID("compressor_history_scale"));
        expect(freeze!=nullptr&&compScale!=nullptr);
        if(historyView&&historyView->onClick&&freeze&&freeze->onClick&&compScale)
        {
            historyView->onClick();
            for(int pass=0;pass<2;++pass){compAudio.clear();proc.processBlock(compAudio,midi);e->refreshMetersNow();}
            expect(freeze->isVisible()&&freeze->isEnabled()&&compScale->isVisible());
            const auto before=comp->liveHistoryEnd();
            freeze->onClick();expect(comp->isHistoryFrozen());
            expectEquals(static_cast<juce::uint64>(comp->displayedHistoryEnd()),static_cast<juce::uint64>(before));
            compAudio.clear();proc.processBlock(compAudio,midi);e->refreshMetersNow();
            expect(comp->liveHistoryEnd()>before);expectEquals(static_cast<juce::uint64>(comp->displayedHistoryEnd()),static_cast<juce::uint64>(before));
            for(int seconds:{1,2,5}){compScale->setSelectedId(seconds,juce::sendNotificationSync);expectEquals(comp->historySeconds(),seconds);}
            freeze->onClick();expect(!comp->isHistoryFrozen());expectEquals(static_cast<juce::uint64>(comp->displayedHistoryEnd()),static_cast<juce::uint64>(comp->liveHistoryEnd()));
            for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1400,800)})
            {
                e->setSize(size.x,size.y);
                for(auto* control:std::array<juce::Component*,3>{freeze,compScale,historyView})
                    expect(!control->getBounds().isEmpty()&&comp->getLocalBounds().contains(control->getBounds()));
                expect(!freeze->getBounds().intersects(compScale->getBounds())&&!freeze->getBounds().intersects(historyView->getBounds()));
            }
            historyView->onClick();expect(!freeze->isVisible()&&!compScale->isVisible());
        }
        e->setLimiterVisible(true);expect(!comp->isVisible()&&comp->refreshIntervalMs()==0&&lim->isVisible());
        e->setCompressorVisible(true);expect(comp->isVisible()&&!lim->isVisible());
        e->setAnalysisVisible(true);expect(!comp->isVisible()&&comp->refreshIntervalMs()==0);
        e->setAnalysisVisible(false);
        begin ("Transient shaper panel controls, live signed gain and exclusive navigation");
        auto* transient=dynamic_cast<synthcat::gui::TransientShaperPanel*>(e->findChildWithID("transient_shaper_panel"));
        auto* transientNav=dynamic_cast<juce::TextButton*>(e->findChildWithID("transient_view"));
        expect(transient!=nullptr&&transientNav!=nullptr);
        if(transient&&transientNav&&transientNav->onClick){
            transientNav->onClick();expect(transient->isVisible()&&!comp->isVisible()&&!lim->isVisible());
            expect(transient->refreshIntervalMs()>0);
            auto* attackBox=transient->findChildWithID(juce::String(pid::transientAttack)+"_knob");
            auto* attackSlider=attackBox?dynamic_cast<juce::Slider*>(attackBox->findChildWithID(pid::transientAttack)):nullptr;
            expect(attackSlider!=nullptr);
            if(attackSlider){attackSlider->setValue(12.,juce::sendNotificationSync);expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::transientAttack)->load(),12.f,1.e-5f);}
            auto* transientBypass=dynamic_cast<juce::ToggleButton*>(transient->findChildWithID(pid::transientBypass));
            expect(transientBypass!=nullptr);
            if(transientBypass){transientBypass->setToggleState(false,juce::sendNotificationSync);expectEquals(proc.apvts.getRawParameterValue(pid::transientBypass)->load(),0.f);}
            juce::AudioBuffer<float> transientAudio(2,480);
            for(int i=0;i<30;++i){for(int ch=0;ch<2;++ch)for(int j=0;j<480;++j)transientAudio.setSample(ch,j,i%10<3?.5f:.03125f);proc.processBlock(transientAudio,midi);e->refreshMetersNow();}
            expect(transient->hasLiveGain());expect(transient->displayedGain().sequence!=0);
            for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1400,800)}){
                e->setSize(size.x,size.y);
                for(auto key:{pid::transientAttack,pid::transientSustain,pid::transientMix}){
                    auto* knob=transient->findChildWithID(juce::String(key)+"_knob");expect(knob&&!knob->getBounds().isEmpty()&&transient->getLocalBounds().contains(knob->getBounds()));
                }
                auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);expect(im.isValid()&&im.getWidth()==size.x&&im.getHeight()==size.y);
                if(dir!=nullptr){const juce::File out{juce::String(dir)};out.createDirectory();auto file=out.getChildFile("editor_transient_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");file.deleteFile();if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))juce::PNGImageFormat().writeImageToStream(im,*stream);}
            }
            auto* transientHistory=dynamic_cast<juce::TextButton*>(transient->findChildWithID("transient_history_view"));
            auto* transientScale=dynamic_cast<juce::ComboBox*>(transient->findChildWithID("transient_history_scale"));
            expect(transientHistory&&transientScale);
            if(transientHistory&&transientHistory->onClick&&transientScale){
                transientHistory->onClick();expect(transient->isHistoryVisible()&&transient->historyCount()>0&&transientScale->isVisible());
                for(int seconds:{1,2,5}){transientScale->setSelectedId(seconds,juce::sendNotificationSync);expectEquals(transientScale->getSelectedId(),seconds);}
                transientScale->setSelectedId(2,juce::sendNotificationSync);
                for(int i=0;i<200;++i){for(int ch=0;ch<2;++ch)for(int j=0;j<480;++j)transientAudio.setSample(ch,j,static_cast<float>(std::sin(juce::MathConstants<double>::twoPi*440.*j/48000.)*(i%20<3?.65:.05)));proc.processBlock(transientAudio,midi);if(i%3==0)e->refreshMetersNow();}
                e->refreshMetersNow();expect(transient->historyCount()>=200);
                for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1400,800)}){
                    e->setSize(size.x,size.y);expect(!transientHistory->getBounds().intersects(transientScale->getBounds()));
                    auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);expect(im.isValid()&&im.getWidth()==size.x&&im.getHeight()==size.y);
                    if(dir!=nullptr){const juce::File out{juce::String(dir)};out.createDirectory();auto file=out.getChildFile("editor_transient_history_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");file.deleteFile();if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))juce::PNGImageFormat().writeImageToStream(im,*stream);}
                }
                transientHistory->onClick();expect(!transient->isHistoryVisible()&&!transientScale->isVisible()&&transient->historyCount()==0);
            }
            begin("Transient shaper presets: host values, bypass preservation and state recall");
            auto* tp=dynamic_cast<juce::ComboBox*>(transient->findChildWithID("transient_preset"));
            expect(tp!=nullptr);
            if(tp){
                constexpr std::array<const char*,3> keys{pid::transientAttack,pid::transientSustain,pid::transientMix};
                auto* bypassParam=proc.apvts.getParameter(pid::transientBypass);
                const float compThreshold=proc.apvts.getRawParameterValue(pid::compressorThreshold)->load();
                for(float bypassValue:{0.f,1.f}){
                    bypassParam->setValueNotifyingHost(bypassValue);
                    for(int i=1;i<=6;++i){
                        tp->setSelectedId(i,juce::sendNotificationSync);e->refreshMetersNow();
                        expectEquals(tp->getSelectedId(),i);
                        const auto* transientValues=synthcat::dynamics::transientPresetForId(i);
                        for(std::size_t j=0;j<keys.size();++j)
                            expectWithinAbsoluteError(proc.apvts.getRawParameterValue(keys[j])->load(),transientValues->values[j],.001f);
                        expectEquals(proc.apvts.getRawParameterValue(pid::transientBypass)->load(),bypassValue);
                        expectEquals(proc.apvts.getRawParameterValue(pid::compressorThreshold)->load(),compThreshold);
                    }
                }
                juce::MemoryBlock saved;proc.getStateInformation(saved);
                auto* attackParam=proc.apvts.getParameter(pid::transientAttack);
                attackParam->setValueNotifyingHost(attackParam->convertTo0to1(-7.f));e->refreshMetersNow();
                expectEquals(tp->getText(),juce::String("Custom"));
                proc.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));e->refreshMetersNow();
                expectEquals(tp->getSelectedId(),6);
                tp->setSelectedId(2,juce::sendNotificationAsync);e->refreshMetersNow();
                expectEquals(tp->getSelectedId(),2); // pending choice is not overwritten by refresh
                tp->onChange();e->refreshMetersNow();expectWithinAbsoluteError(proc.apvts.getRawParameterValue(pid::transientAttack)->load(),3.f,.001f);
                for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1400,800)}){
                    e->setSize(size.x,size.y);expect(!tp->getBounds().isEmpty()&&transient->getLocalBounds().contains(tp->getBounds()));
                    if(transientHistory)expect(!tp->getBounds().intersects(transientHistory->getBounds()));
                    if(transientScale)expect(!tp->getBounds().intersects(transientScale->getBounds()));
                    if(dir!=nullptr){const juce::File out{juce::String(dir)};out.createDirectory();auto file=out.getChildFile("editor_transient_presets_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");file.deleteFile();auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))juce::PNGImageFormat().writeImageToStream(im,*stream);}
                }
            }
            e->setCompressorVisible(true);expect(!transient->isVisible()&&transient->refreshIntervalMs()==0&&comp->isVisible());
            transientNav->onClick();expect(transient->isVisible()&&!comp->isVisible());
            e->setAnalysisVisible(true);expect(!transient->isVisible()&&transient->refreshIntervalMs()==0);
            e->setTransientVisible(true);proc.releaseResources();e->refreshMetersNow();expect(!transient->hasLiveGain());expect(transient->historyCount()==0);
            e->setTransientVisible(false);
        }

    }
};

static EditorRenderTests editorRenderTests;

namespace {
class MultibandEditorTests final : public synthcat::test::SynthCatTest {
    static juce::Component* find(juce::Component& parent,const juce::String& id){
        if(parent.getComponentID()==id)return &parent;
        for(auto* c:parent.getChildren())if(auto* f=find(*c,id))return f;
        return nullptr;
    }
public:
    MultibandEditorTests():SynthCatTest("Phase 7: multiband editor"){}
    void runTest() override {
        using Mode=SynthCatProcessor::ExperimentalMultiband;namespace id=synthcat::params::id;
        begin("Conventional editor does not expose experimental controls");
        {SynthCatProcessor p;std::unique_ptr<juce::AudioProcessorEditor> e(p.createEditor());expect(!find(*e,"multiband_view"));expect(!find(*e,"multiband_panel"));}
        begin("Selectable mode: requested vs active, fixed FIR cuts, host state and geometry");
        {
            SynthCatProcessor p(Mode::selectable);p.setRateAndBufferSizeDetails(48000.,480);p.prepareToPlay(48000.,480);
            std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
            e->setMultibandVisible(true);auto* panel=dynamic_cast<synthcat::gui::ThreeBandPanel*>(find(*e,"multiband_panel"));
            auto* mode=dynamic_cast<juce::ComboBox*>(find(*e,id::multibandPhase));auto* status=dynamic_cast<juce::Label*>(find(*e,"multiband_phase_status"));
            auto* lo=dynamic_cast<juce::Slider*>(find(*e,id::multibandLowCut));auto* hi=dynamic_cast<juce::Slider*>(find(*e,id::multibandHighCut));
            expect(panel&&mode&&status&&lo&&hi);if(!panel||!mode||!status||!lo||!hi)return;
            for(const auto& ids:id::multibandBand)
            { auto* ratio=dynamic_cast<juce::Slider*>(find(*panel,ids[id::ratio]));expect(ratio!=nullptr);if(ratio){expect(ratio->getTextFromValue(2.0)=="2:1");expectWithinAbsoluteError(ratio->getValueFromText("4.25:1"),4.25,.001);} }
            panel->refreshNow();expectEquals(mode->getSelectedId(),1);expect(status->getText()=="Active: IIR");expect(lo->isEnabled()&&hi->isEnabled());
            const int initial=p.getLatencySamples();mode->setSelectedId(2,juce::sendNotificationSync);panel->refreshNow();
            expectEquals(p.apvts.getRawParameterValue(id::multibandPhase)->load(),1.f);expect(status->getText().contains("pending"));expect(lo->isEnabled());expectEquals(p.getLatencySamples(),initial);
            p.releaseResources();panel->refreshNow();expect(status->getText().contains("not prepared"));p.prepareToPlay(48000.,480);panel->refreshNow();
            expect(status->getText()=="Active: FIR");expect(!lo->isEnabled()&&!hi->isEnabled());expectEquals(p.getLatencySamples(),initial+1216);
            e->refreshMetersNow();auto* latencyLabel=dynamic_cast<juce::Label*>(find(*e,"processor_latency"));expect(latencyLabel&&latencyLabel->getText().contains("3592 smp")&&latencyLabel->getText().contains("74.83 ms"));
            auto* param=p.apvts.getParameter(id::multibandPhase);param->setValueNotifyingHost(0.f);panel->refreshNow();expectEquals(mode->getSelectedId(),1);expect(status->getText().contains("pending"));expect(!lo->isEnabled());
            for(auto size:{juce::Point<int>{880,560},{1400,800}}){e->setSize(size.x,size.y);panel->refreshNow();
                for(auto* c:{static_cast<juce::Component*>(mode),static_cast<juce::Component*>(status),static_cast<juce::Component*>(lo),static_cast<juce::Component*>(hi)})
                    expect(c->isVisible()&&!c->getBounds().isEmpty()&&panel->getLocalBounds().contains(panel->getLocalArea(c,c->getLocalBounds())));
                for(const auto& ids:id::multibandBand){for(auto* key:ids){auto* c=find(*panel,key);expect(c&&!c->getBounds().isEmpty());}}
                auto* expand=dynamic_cast<juce::TextButton*>(find(*panel,"multiband_history_expand"));expect(expand!=nullptr);if(!expand)return;
                const auto compact=panel->historyBounds();const auto compactPlot=panel->historyPlotBounds();expect(compact.getHeight()>=95);expect(compactPlot.getHeight()>=50);expect(panel->bandControlsBounds().getHeight()>=113);
                expect(!compact.intersects(panel->bandControlsBounds()));expect(compact.contains(expand->getBounds()));
                expand->onClick();expect(panel->isHistoryExpanded());expect(panel->historyBounds().getHeight()>=compact.getHeight()+113);
                panel->selectBand(2);auto* bandSlider=find(*panel,id::multibandBand[2][id::threshold]);expect(bandSlider&&!bandSlider->getParentComponent()->getParentComponent()->isVisible());
                logMessage("  history "+juce::String(size.x)+"x"+juce::String(size.y)+" compact="+juce::String(compact.getHeight())+" plot="+juce::String(compactPlot.getHeight())+" expanded="+juce::String(panel->historyBounds().getHeight()));
                expand->onClick();expect(!panel->isHistoryExpanded());expect(panel->historyBounds()==compact);expect(bandSlider&&bandSlider->getParentComponent()->getParentComponent()->isVisible());panel->selectBand(0);

                if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){juce::File out{juce::String(dir)};out.createDirectory();auto file=out.getChildFile(juce::String("multiband_selectable_pending_")+juce::String(size.x)+"x"+juce::String(size.y)+".png");file.deleteFile();auto image=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))expect(juce::PNGImageFormat().writeImageToStream(image,*stream));}
            }
            p.releaseResources();p.prepareToPlay(48000.,480);panel->refreshNow();expect(status->getText()=="Active: IIR");expect(lo->isEnabled()&&hi->isEnabled());expectEquals(p.getLatencySamples(),initial);e->refreshMetersNow();expect(latencyLabel&&latencyLabel->getText().contains("2376 smp")&&latencyLabel->getText().contains("49.50 ms"));p.releaseResources();
        }
        begin("Live phase policy selector: pending policy, active mode and constant latency");
        {
            SynthCatProcessor p(Mode::selectable);p.setRateAndBufferSizeDetails(48000.,480);p.prepareToPlay(48000.,480);
            std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
            e->setMultibandVisible(true);auto* panel=dynamic_cast<synthcat::gui::ThreeBandPanel*>(find(*e,"multiband_panel"));
            auto* mode=dynamic_cast<juce::ComboBox*>(find(*e,id::multibandPhase));auto* policy=dynamic_cast<juce::ComboBox*>(find(*e,id::multibandLatencyPolicy));auto* status=dynamic_cast<juce::Label*>(find(*e,"multiband_phase_status"));
            expect(panel&&mode&&policy&&status);if(!panel||!mode||!policy||!status)return;
            policy->setSelectedId(2,juce::sendNotificationSync);panel->refreshNow();expect(status->getText().contains("policy pending"));expectEquals(p.getLatencySamples(),2376);
            p.releaseResources();p.prepareToPlay(48000.,480);panel->refreshNow();expect(status->getText().contains("live"));expectEquals(p.getLatencySamples(),3592);
            mode->setSelectedId(2,juce::sendNotificationSync);juce::AudioBuffer<float> buffer(2,480);buffer.clear();juce::MidiBuffer midi;juce::AudioBuffer<float> view(buffer.getArrayOfWritePointers(),2,17);p.processBlock(view,midi);panel->refreshNow();expect(status->getText().contains("switching"));expectEquals(p.getLatencySamples(),3592);
            p.processBlock(buffer,midi);panel->refreshNow();expect(status->getText().contains("FIR"));expectEquals(p.getLatencySamples(),3592);
            for(int block=0;block<520;++block){buffer.clear();p.processBlock(buffer,midi);}
            panel->refreshNow();expect(panel->hasLiveData()&&panel->historyCount()==512);
            mode->setSelectedId(1,juce::sendNotificationSync);p.processBlock(view,midi);panel->refreshNow();expect(panel->hasLiveData()&&panel->historyCount()==512);
            p.releaseResources();p.setRateAndBufferSizeDetails(32000.,480);p.prepareToPlay(32000.,480);panel->refreshNow();
            expect(status->getText().contains("unavailable"));expect(!panel->hasLiveData());
            auto* cut=dynamic_cast<juce::Slider*>(find(*e,id::multibandLowCut));expect(cut&&!cut->isEnabled());
            p.releaseResources();p.setRateAndBufferSizeDetails(48000.,480);p.prepareToPlay(48000.,480);panel->refreshNow();expect(status->getText().contains("IIR")&&cut&&cut->isEnabled());
            for(auto size:{juce::Point<int>{880,560},{1400,800}}){e->setSize(size.x,size.y);panel->refreshNow();expect(policy->isVisible()&&!policy->getBounds().isEmpty()&&panel->getLocalBounds().contains(panel->getLocalArea(policy,policy->getLocalBounds())));}
            // Capture selectable UI with populated live history.
            if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){
                auto set=[&](const char* key,float value){auto* param=p.apvts.getParameter(key);param->setValueNotifyingHost(param->convertTo0to1(value));};
                set(id::multibandBypass,0.f);for(unsigned k=0;k<3;++k){const auto& ids=id::multibandBand[k];set(ids[id::threshold],-19.f-static_cast<float>(k)*3.f);set(ids[id::ratio],3.f);}
                for(int block=0;block<550;++block){for(int i=0;i<480;++i){const double t=(block*480+i)/48000.;const auto x=static_cast<float>((.25+.15*std::sin(6.283*t))*std::sin(565.4867*t)+(.18+.1*std::sin(9.42*t))*std::sin(5654.867*t)+(.14+.08*std::sin(4.398*t))*std::sin(31415.9265*t));buffer.setSample(0,i,x);buffer.setSample(1,i,.7f*x);}p.processBlock(buffer,midi);}
                e->setSize(880,560);e->refreshMetersNow();auto* latencyLabel=dynamic_cast<juce::Label*>(find(*e,"processor_latency"));expect(latencyLabel&&latencyLabel->getText().contains("3592 smp"));expect(panel->hasLiveData());expectEquals(static_cast<int>(panel->historyCount()),512);
                juce::File out{juce::String(dir)};out.createDirectory();for(bool expanded:{false,true}){panel->setHistoryExpanded(expanded);auto file=out.getChildFile(expanded?"multiband_live_expanded.png":"multiband_live_compact.png");file.deleteFile();auto image=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))expect(juce::PNGImageFormat().writeImageToStream(image,*stream));}panel->setHistoryExpanded(false);
            }
            p.releaseResources();
        }
        begin("Phase 8: per-band detector source attachments, recall and compact geometry");
        for(auto mode:{Mode::minimumPhase,Mode::linearPhase,Mode::selectable}){
            SynthCatProcessor p(mode);
            std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
            auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)continue;
            e->setMultibandVisible(true);
            auto* panel=dynamic_cast<synthcat::gui::ThreeBandPanel*>(find(*e,"multiband_panel"));expect(panel!=nullptr);if(!panel)continue;
            std::array<juce::ComboBox*,3> selectors{};
            bool all=true;
            for(unsigned k=0;k<3;++k){
                selectors[k]=dynamic_cast<juce::ComboBox*>(find(*panel,id::multibandDetectorSource[k]));
                expect(selectors[k]!=nullptr);all=all&&selectors[k]!=nullptr;
            }
            if(!all)continue;
            for(unsigned k=0;k<3;++k){expectEquals(selectors[k]->getSelectedId(),1);expectEquals(selectors[k]->getNumItems(),3);}
            for(unsigned k=0;k<3;++k){
                panel->selectBand(k);selectors[k]->setSelectedId(static_cast<int>(k)+1,juce::sendNotificationSync);
                expectEquals(p.apvts.getRawParameterValue(id::multibandDetectorSource[k])->load(),static_cast<float>(k));
            }
            for(unsigned k=0;k<3;++k)expectEquals(p.apvts.getRawParameterValue(id::multibandDetectorSource[k])->load(),static_cast<float>(k));
            juce::MemoryBlock saved;p.getStateInformation(saved);
            for(unsigned k=0;k<3;++k){auto* param=p.apvts.getParameter(id::multibandDetectorSource[k]);param->setValueNotifyingHost(param->convertTo0to1(2.f-static_cast<float>(k)));expectEquals(selectors[k]->getSelectedId(),3-static_cast<int>(k));}
            p.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            for(unsigned k=0;k<3;++k){expectEquals(p.apvts.getRawParameterValue(id::multibandDetectorSource[k])->load(),static_cast<float>(k));expectEquals(selectors[k]->getSelectedId(),static_cast<int>(k)+1);}
            juce::XmlElement legacy("SYNTHCAT_STATE");legacy.setAttribute("stateVersion",3);
            juce::AudioProcessor::copyXmlToBinary(legacy,saved);p.setStateInformation(saved.getData(),static_cast<int>(saved.getSize()));
            for(unsigned k=0;k<3;++k){expectEquals(p.apvts.getRawParameterValue(id::multibandDetectorSource[k])->load(),0.f);expectEquals(selectors[k]->getSelectedId(),1);}
            for(auto size:{juce::Point<int>{880,560},{1000,580},{1400,800},{1800,1100}}){
                e->setSize(size.x,size.y);
                for(unsigned k=0;k<3;++k){panel->selectBand(k);auto* source=selectors[k];auto* page=source->getParentComponent();
                    expect(page&&page->isVisible());expect(source->getBounds().getWidth()>=75);expect(source->getBounds().getHeight()>=18);
                    if(!page)continue;
                    expect(page->getLocalBounds().contains(source->getBounds()));
                    for(unsigned j:{8u,9u,10u}){auto* sibling=find(*page,id::multibandBand[k][j]);expect(sibling&&!sibling->getBounds().intersects(source->getBounds()));}
                    for(unsigned j=0;j<3;++j)expect(selectors[j]->getParentComponent()->isVisible()==(j==k));
                    panel->setHistoryExpanded(true);expect(!page->isVisible());panel->setHistoryExpanded(false);expect(page->isVisible());
                }
            }
        }
        begin("Both modes: attachments, exclusive views, live history, resize, release");
        for(auto mode:{Mode::minimumPhase,Mode::linearPhase}){
            SynthCatProcessor p(mode);p.setRateAndBufferSizeDetails(48000.,480);p.prepareToPlay(48000.,480);
            std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
            auto* panel=dynamic_cast<synthcat::gui::ThreeBandPanel*>(find(*e,"multiband_panel"));auto* nav=dynamic_cast<juce::TextButton*>(find(*e,"multiband_view"));expect(panel&&nav);if(!panel||!nav)return;
            expect(!panel->isVisible());nav->onClick();expect(panel->isVisible());expect(!panel->hasLiveData());
            auto* bypass=dynamic_cast<juce::ToggleButton*>(find(*panel,id::multibandBypass));auto* mix=dynamic_cast<juce::Slider*>(find(*panel,id::multibandMix));expect(bypass&&mix);if(!bypass||!mix)return;
            bypass->setToggleState(false,juce::sendNotificationSync);mix->setValue(80.,juce::sendNotificationSync);expectEquals(p.apvts.getRawParameterValue(id::multibandBypass)->load(),0.f);expectEquals(p.apvts.getRawParameterValue(id::multibandMix)->load(),80.f);
            for(auto* cut:{id::multibandLowCut,id::multibandHighCut}){
                auto* slider=dynamic_cast<juce::Slider*>(find(*panel,cut));expect((slider!=nullptr)==(mode==Mode::minimumPhase));
                if(slider){const auto value=slider->getMinimum()+50.;slider->setValue(value,juce::sendNotificationSync);expectWithinAbsoluteError(p.apvts.getRawParameterValue(cut)->load(),static_cast<float>(value),.001f);}
            }
            for(auto size:{juce::Point<int>{880,560},{1000,580},{1400,800},{1800,1100}}){e->setSize(size.x,size.y);
                for(unsigned k=0;k<3;++k){panel->selectBand(k);expect(panel->selectedBand()==k);const auto& ids=id::multibandBand[k];
                    for(unsigned c=0;c<ids.size();++c){auto* control=find(*panel,ids[c]);expect(control!=nullptr);if(!control)continue;
                        expect(control->isVisible()&&!control->getBounds().isEmpty()&&panel->getLocalBounds().contains(panel->getLocalArea(control,control->getLocalBounds())));
                        if(auto* slider=dynamic_cast<juce::Slider*>(control)){const double value=slider->getMinimum()+.25*(slider->getMaximum()-slider->getMinimum());slider->setValue(value,juce::sendNotificationSync);expectWithinAbsoluteError(p.apvts.getRawParameterValue(ids[c])->load(),static_cast<float>(slider->getValue()),.001f);}
                        if(auto* combo=dynamic_cast<juce::ComboBox*>(control)){combo->setSelectedId(2,juce::sendNotificationSync);expectEquals(p.apvts.getRawParameterValue(ids[c])->load(),1.f);}
                        if(auto* button=dynamic_cast<juce::ToggleButton*>(control)){button->setToggleState(true,juce::sendNotificationSync);expectEquals(p.apvts.getRawParameterValue(ids[c])->load(),1.f);button->setToggleState(false,juce::sendNotificationSync);}
                    }
                }
                expect(e->getLocalBounds().contains(nav->getBounds()));
            }
            // Host -> GUI direction, then choose representative compressor settings for live render.
            const auto set=[&](const char* paramId,float value){auto* parameter=p.apvts.getParameter(paramId);parameter->setValueNotifyingHost(parameter->convertTo0to1(value));};
            for(unsigned k=0;k<3;++k){const auto& ids=id::multibandBand[k];
                const std::array<float,8> values{-19.f-static_cast<float>(k)*3.f,3.f,6.f,8.f,120.f,0.f,100.f,100.f};
                for(unsigned c=0;c<8;++c){set(ids[c],values[c]);auto* slider=dynamic_cast<juce::Slider*>(find(*panel,ids[c]));expect(slider!=nullptr);if(slider)expectWithinAbsoluteError(static_cast<float>(slider->getValue()),values[c],.001f);}
                set(ids[id::detector],0.f);set(ids[id::solo],0.f);set(ids[id::mute],0.f);
                auto* detector=dynamic_cast<juce::ComboBox*>(find(*panel,ids[id::detector]));expect(detector&&detector->getSelectedId()==1);
            }
            set(id::multibandMix,100.f);if(mode==Mode::minimumPhase){set(id::multibandLowCut,180.f);set(id::multibandHighCut,2500.f);}
            // Live, varying tones; input is replenished every callback.
            juce::AudioBuffer<float> audio(2,480);juce::MidiBuffer midi;
            for(int block=0;block<550;++block){for(int i=0;i<480;++i){const auto time=static_cast<double>(block*480+i)/48000.;const auto x=static_cast<float>((.25+.15*std::sin(6.283*time))*(std::sin(6.283*90*time)+std::sin(6.283*900*time)+std::sin(6.283*5000*time)));audio.setSample(0,i,x);audio.setSample(1,i,.7f*x);}p.processBlock(audio,midi);}
            e->refreshMetersNow();expect(panel->hasLiveData());expectEquals(static_cast<int>(panel->historyCount()),512);
            // A dirty history may be refreshed and resized without building any paths.
            for(auto size:{juce::Point<int>{880,560},{1400,800}}){
                e->setSize(size.x,size.y);panel->selectBand(1);
                const auto bounds=panel->getLocalBounds();
                const auto titleClip=juce::Rectangle<int>(12,12,bounds.getWidth()/2-12,20);
                const auto statusClip=panel->statusBounds();
                const auto graphClip=panel->historyBounds().reduced(1);
                const auto draw=[&](juce::Rectangle<int> r){juce::Image image(juce::Image::ARGB,bounds.getWidth(),bounds.getHeight(),true);juce::Graphics g(image);g.reduceClipRegion(r);panel->paint(g);return image;};
                const auto sameRegion=[&](const juce::Image& a,const juce::Image& b,juce::Rectangle<int> r){unsigned different=0;for(int y=r.getY();y<r.getBottom();++y)for(int x=r.getX();x<r.getRight();++x)different+=a.getPixelAt(x,y)!=b.getPixelAt(x,y)?1u:0u;return different;};
                const auto before=panel->pathBuildCount();
                audio.clear();p.processBlock(audio,midi);panel->refreshNow();
                const auto titleImage=draw(titleClip);const auto statusImage=draw(statusClip);
                expect(panel->pathBuildCount()==before,"Partial paint outside the plot must not rebuild paths");
                const auto full=draw(bounds);expect(panel->pathBuildCount()==before+1,"First full paint builds exactly once");
                const auto graphImage=draw(graphClip);expect(panel->pathBuildCount()==before+1,"Unchanged history reuses paths");
                // Software rasterisation can round edge coverage differently for clipped glyphs.
                // Bound that difference explicitly instead of ignoring mismatching pixels.
                unsigned titleDifferences=0;int titleMaxDelta=0;
                for(int y=titleClip.getY();y<titleClip.getBottom();++y)for(int x=titleClip.getX();x<titleClip.getRight();++x){
                    const auto a=titleImage.getPixelAt(x,y),b=full.getPixelAt(x,y);if(a==b)continue;++titleDifferences;
                    const int delta=std::max({std::abs(int(a.getRed())-int(b.getRed())),std::abs(int(a.getGreen())-int(b.getGreen())),std::abs(int(a.getBlue())-int(b.getBlue())),std::abs(int(a.getAlpha())-int(b.getAlpha()))});
                    titleMaxDelta=std::max(titleMaxDelta,delta);
                    logMessage("  title clip pixel "+juce::String(x)+","+juce::String(y)+" channel delta "+juce::String(delta));
                }
                expect(titleDifferences<=1&&titleMaxDelta<=1,"Title clip: at most one pixel differing by one 8-bit channel level");
                expectEquals(static_cast<int>(sameRegion(statusImage,full,statusClip)),0,"Status clip equals full paint");
                expectEquals(static_cast<int>(sameRegion(graphImage,full,graphClip)),0,"History clip equals full paint");
                set(id::multibandBypass,1.f);panel->refreshNow();const auto bypassImage=draw(statusClip);
                expect(sameRegion(statusImage,bypassImage,statusClip)>0,"Status updates without new audio");
                set(id::multibandBypass,0.f);panel->refreshNow();expectEquals(static_cast<int>(sameRegion(statusImage,draw(statusClip),statusClip)),0);
                panel->selectBand(2);draw(graphClip);expect(panel->pathBuildCount()==before+1,"Selecting another band changes stroke style, not geometry");
            }
            for(auto size:{juce::Point<int>{880,560},{1400,800}}){e->setSize(size.x,size.y);panel->selectBand(1);auto image=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);expect(image.isValid());expectEquals(image.getWidth(),size.x);expectEquals(image.getHeight(),size.y);
                if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){juce::File out{juce::String(dir)};out.createDirectory();auto file=out.getChildFile(juce::String("multiband_")+(mode==Mode::minimumPhase?"IIR_":"FIR_")+juce::String(size.x)+"x"+juce::String(size.y)+".png");file.deleteFile();if(auto stream=std::unique_ptr<juce::FileOutputStream>(file.createOutputStream()))expect(juce::PNGImageFormat().writeImageToStream(image,*stream));}
            }
            e->setCompressorVisible(true);expect(!panel->isVisible());nav->onClick();expect(panel->isVisible());e->setAnalysisVisible(true);expect(!panel->isVisible());nav->onClick();expect(panel->isVisible());
            p.releaseResources();e->refreshMetersNow();expect(!panel->hasLiveData());expectEquals(static_cast<int>(panel->historyCount()),0);
        }
    }
};
static MultibandEditorTests multibandEditorTests;
}
