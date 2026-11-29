#include <cstdlib>
#include <chrono>
#include <thread>
#include <memory>
#include <set>

#include "EbuCases.h"
#include "PluginEditor.h"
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

    }
};

static EditorRenderTests editorRenderTests;
