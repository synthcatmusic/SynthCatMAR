#include "PluginEditor.h"
#include "SynthCatTest.h"
#include <cstdlib>
#include <memory>

namespace
{
    juce::Component* findChainComponent (juce::Component& parent, const juce::String& id)
    {
        if (parent.getComponentID() == id) return &parent;
        for (int i = 0; i < parent.getNumChildComponents(); ++i)
            if (auto* found = findChainComponent (*parent.getChildComponent (i), id)) return found;
        return nullptr;
    }

    class SignalChainEditorTests final : public synthcat::test::SynthCatTest
    {
    public:
        SignalChainEditorTests() : SynthCatTest ("v0.7.1: signal chain editor") {}

        void runTest() override
        {
            using Mode = SynthCatProcessor::ExperimentalMultiband;
            for (const auto mode : { Mode::disabled, Mode::selectable })
            {
                begin (mode == Mode::disabled ? "Routing controls without multiband" : "Routing controls with multiband");
                auto owner = std::make_unique<SynthCatProcessor> (mode);
                auto& p = *owner;
                p.setRateAndBufferSizeDetails (48000, 480);
                p.prepareToPlay (48000, 480);
                const auto defaults = p.getChain().getRequestedOrder();
                const auto latency = p.getLatencySamples();
                std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
                auto* e = dynamic_cast<SynthCatEditor*> (editor.get());
                expect (e != nullptr);
                if (e == nullptr) continue;
                e->setSize (880, 560);
                auto button = [&] (const juce::String& id) { return dynamic_cast<juce::TextButton*> (findChainComponent (*e, id)); };
                auto* view = button ("signal_chain_view");
                auto* panel = findChainComponent (*e, "signal_chain_panel");
                expect (view != nullptr && panel != nullptr);
                if (view == nullptr || panel == nullptr) continue;
                expect (!panel->isVisible());
                expect (!view->getBounds().isEmpty() && e->getLocalBounds().contains (view->getBounds()));
                view->onClick();
                expect (panel->isVisible());
                auto* up = button ("chain_up_1");
                auto* down = button ("chain_down_1");
                auto* last = button ("chain_down_" + juce::String (defaults.size() - 3));
                auto* anchored = button ("chain_up_0");
                auto* reset = button ("chain_reset");
                auto* status = dynamic_cast<juce::Label*> (findChainComponent (*e, "chain_status"));
                expect (up && down && last && anchored && reset && status);
                if (!(up && down && last && anchored && reset && status)) continue;
                expect (!up->isEnabled() && down->isEnabled() && !last->isEnabled());
                expect (!anchored->isVisible() && !reset->isEnabled());
                down->onClick();
                auto swapped = defaults;
                const auto first = defaults[1];
                swapped.set (1, defaults[2]);
                swapped.set (2, first);
                expect (p.getChain().getRequestedOrder() == swapped);
                expect (p.getChain().getActiveOrder() == defaults);
                expect (status->getText().startsWith ("PENDING"));
                expect (reset->isEnabled());
                expectEquals (p.getLatencySamples(), latency);
                // Process one block, then enough to finish the existing routing transition.
                juce::AudioBuffer<float> audio (2, 480);
                juce::MidiBuffer midi;
                audio.clear();
                p.processBlock (audio, midi);
                e->refreshMetersNow();
                expect (p.getChain().isTransitioning());
                expect (status->getText().startsWith ("TRANSITIONING"));
                for (int block = 0; block < 24; ++block)
                {
                    audio.clear();
                    p.processBlock (audio, midi);
                }
                e->refreshMetersNow();
                expect (p.getChain().getActiveOrder() == swapped && !p.getChain().isTransitioning());
                expectEquals (status->getText(), juce::String ("ORDER APPLIED"));
                expectEquals (p.getLatencySamples(), latency);
                juce::MemoryBlock state;
                p.getStateInformation (state);
                auto restored = std::make_unique<SynthCatProcessor> (mode);
                restored->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
                expect (restored->getChain().getRequestedOrder() == swapped);

                // A stale row callback must not move a different module after a host restore.
                p.getChain().requestOrder (defaults);
                down->onClick();
                expect (p.getChain().getRequestedOrder() == defaults);
                down->onClick();
                expect (p.getChain().getRequestedOrder() == swapped);
                reset->onClick();
                expect (p.getChain().getRequestedOrder() == defaults);
                expect (!reset->isEnabled());

                for (auto size : { juce::Point<int> (880, 560), juce::Point<int> (1400, 800) })
                {
                    e->setSize (size.x, size.y);
                    expect (panel->getWidth() > 0 && panel->getHeight() > 0);
                    for (int i = 0; i < defaults.size(); ++i)
                    {
                        auto* name = findChainComponent (*e, "chain_name_" + juce::String (i));
                        expect (name && name->isVisible() && !name->getBounds().isEmpty()
                                && panel->getLocalBounds().contains (name->getBounds()));
                    }
                    auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
                    expectEquals (image.getWidth(), size.x);
                    expectEquals (image.getHeight(), size.y);
                    if (mode == Mode::selectable)
                        if (const char* dir = std::getenv ("SYNTHCAT_SCREENSHOT_DIR"))
                        {
                            const juce::File folder (juce::String::fromUTF8 (dir));
                            folder.createDirectory();
                            auto file = folder.getChildFile ("signal_chain_" + juce::String (size.x) + "x" + juce::String (size.y) + ".png");
                            file.deleteFile();
                            if (auto stream = file.createOutputStream())
                                expect (juce::PNGImageFormat().writeImageToStream (image, *stream));
                        }
                }
                e->setCompressorVisible (true);
                expect (!panel->isVisible());
                view->onClick();
                expect (panel->isVisible());
                e->setAnalysisVisible (true);
                expect (!panel->isVisible());
                editor.reset();
                p.releaseResources();
            }
        }
    };
    SignalChainEditorTests signalChainEditorTests;
}
