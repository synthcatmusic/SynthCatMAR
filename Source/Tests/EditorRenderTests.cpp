#include <cstdlib>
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
    }
};

static EditorRenderTests editorRenderTests;
