#include "PluginEditor.h"
#include "SynthCatTest.h"
#include <cstdlib>
#include <memory>

namespace
{
    class SignalChainEditorTests final : public synthcat::test::SynthCatTest
    {
    public:
        SignalChainEditorTests() : SynthCatTest ("v0.7.1: tab navigation and signal chain") {}

        void runTest() override
        {
            begin ("Adaptive tab strip geometry: current and future module counts");
            using Layout = synthcat::gui::TabStripLayout;
            constexpr int full = 110, compact = 72;
            for (int n=1; n<=16; ++n)
                for (int width : {0, 100, 120, 200, 320, 556, 576, 720, 1020, 1420, 1760})
                {
                    const auto p = Layout::calculate (width,n,full,compact);
                    expect (p.compact == (width < n*full));
                    expect (p.overflow == (width < n*compact));
                    expect (p.count >= 0 && p.count <= n);
                    expectEquals (p.first,0);
                    if (p.count > 0)
                    {
                        expect (p.available / p.count >= (p.compact ? compact : full));
                        const auto last = Layout::calculate (width,n,full,compact,999);
                        expectEquals (last.first+last.count,n);
                        const auto reveal = Layout::calculate (width,n,full,compact,0,n-1);
                        expect (reveal.contains (n-1));
                        const auto back = Layout::calculate (width,n,full,compact,reveal.first,0);
                        expect (back.contains (0));
                    }
                }
            const auto five = Layout::calculate (556,5,full,compact);
            const auto six = Layout::calculate (556,6,full,compact);
            const auto ten = Layout::calculate (556,10,full,compact);
            expect (!five.compact && !five.overflow && five.count == 5);
            expect (six.compact && !six.overflow && six.count == 6);
            expect (ten.compact && ten.overflow && ten.count == 7);
            expect (Layout::calculate (556,10,full,compact,1).first == 1);
            // Measured text, not a hardcoded English length, can force abbreviation.
            expect (Layout::calculate (556,5,140,80).compact);
            expect (!Layout::calculate (1020,6,140,80).compact);
            expect (Layout::calculate (556,6,140,100).overflow);

            begin ("Adaptive labels retain full title, tooltip and unchanged drag semantics");
            synthcat::gui::NavigationTab sample ("SATURATION", "SAT", true);
            synthcat::gui::NavigationTab fixed ("LIMITER", "LIM", false, true);
            synthcat::gui::NavigationTab analyser ("SPECTRUM", "FFT");
            for (auto* tab : {&sample,&fixed,&analyser})
            {
                expect (tab->requiredCellWidth (false) > tab->requiredCellWidth (true));
                expectEquals (tab->getButtonText(),tab->getFullName());
                tab->setCompact (true);
                expectEquals (tab->getButtonText(),tab->getCompactName());
                expectEquals (tab->getTitle(),tab->getFullName());
                expect (tab->getTooltip().contains (tab->getFullName()));
                tab->setCompact (false);
                expectEquals (tab->getButtonText(),tab->getFullName());
            }
            expect (sample.isMovable() && !fixed.isMovable() && fixed.isLocked() && !analyser.isMovable());

            using Mode = SynthCatProcessor::ExperimentalMultiband;
            for (const auto mode : { Mode::disabled, Mode::selectable })
            {
                begin (mode == Mode::disabled ? "Routing tabs without multiband" : "Routing tabs with multiband");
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
                e->setSize (880,560);
                auto button = [&] (const char* id) { return dynamic_cast<juce::TextButton*> (e->findChildWithID (id)); };
                auto tab = [&] (const char* id) { return dynamic_cast<synthcat::gui::NavigationTab*> (e->findChildWithID (id)); };
                auto* analysis = button ("analysis_mode");
                auto* processing = button ("processing_mode");
                auto* reset = button ("chain_reset");
                auto* status = dynamic_cast<juce::Label*> (e->findChildWithID ("chain_status"));
                auto* saturation = tab ("saturation_view");
                auto* compressor = tab ("compressor_view");
                auto* limiter = tab ("limiter_view");
                auto* transient = tab ("transient_view");
                auto* multi = tab ("multiband_view");
                auto* loud = tab ("loudness_view");
                auto* spectrum = tab ("spectrum_view");
                auto* stereo = tab ("stereo_view");
                expect (analysis && processing && reset && status && saturation && compressor && limiter && transient && loud && spectrum && stereo);
                if (!(analysis && processing && reset && status && saturation && compressor && limiter && transient && loud && spectrum && stereo)) continue;
                expect ((multi != nullptr) == (mode == Mode::selectable));
                expect (loud->isVisible() && !saturation->isVisible());
                expect (!loud->isMovable() && !spectrum->isMovable() && !stereo->isMovable());
                expect (!loud->onDragBegin && !stereo->onDragEnd && !spectrum->onKeyboardMove);
                expect (!limiter->isMovable() && limiter->isLocked() && !limiter->onDragBegin);
                expect (saturation->isMovable() && compressor->isMovable() && transient->isMovable());
                expect (analysis->getToggleState() && !processing->getToggleState());
                spectrum->onClick();
                expect (p.getAnalysisVisible() && !p.getDisplayPreferences().scope && spectrum->getToggleState());
                stereo->onClick();
                expect (p.getAnalysisVisible() && p.getDisplayPreferences().scope && stereo->getToggleState());
                processing->onClick();
                expect (saturation->isVisible() && !stereo->isVisible() && !reset->isEnabled());
                compressor->onClick();
                expect (compressor->getToggleState());
                expect (saturation->getRight() <= compressor->getX() && compressor->getRight() <= transient->getX());
                expect (limiter->getX() >= transient->getRight());
                auto* back = button ("tabs_scroll_left");
                auto* forward = button ("tabs_scroll_right");
                expect (back && forward && !back->isVisible() && !forward->isVisible());
                expect (saturation->getTooltip().contains ("SATURATION") && limiter->getTooltip().contains ("LIMITER"));
                for (auto size : {juce::Point<int>(880,560),juce::Point<int>(910,560),juce::Point<int>(1400,800)})
                {
                    e->setSize (size.x,size.y);
                    const bool compactLabels = saturation->getButtonText() == saturation->getCompactName();
                    for (auto* t : {saturation,compressor,transient,multi,limiter})
                        if (t)
                        {
                            expect (t->isVisible() && t->getWidth() >= 70);
                            expectEquals (t->getButtonText(),compactLabels ? t->getCompactName() : t->getFullName());
                            expect (t->getWidth()+2 >= t->requiredCellWidth (compactLabels));
                        }
                    if (size.x == 1400) expect (!compactLabels);
                    expect (p.getChain().getRequestedOrder() == defaults);
                }
                e->setSize (880,560);
                expect (static_cast<bool> (saturation->onDragBegin) && static_cast<bool> (saturation->onDragMove) && static_cast<bool> (saturation->onDragEnd));
                if (!saturation->onDragBegin || !saturation->onDragMove || !saturation->onDragEnd) continue;
                saturation->onDragBegin();
                saturation->onDragMove (compressor->getBounds().getCentre());
                expect (p.getChain().getRequestedOrder() == defaults); // preview is not a DSP request
                saturation->onDragEnd (compressor->getBounds().getCentre());
                auto swapped = defaults;
                swapped.set (1,defaults[2]); swapped.set (2,defaults[1]);
                expect (p.getChain().getRequestedOrder() == swapped);
                expect (p.getChain().getActiveOrder() == defaults);
                expect (compressor->getRight() <= saturation->getX());
                expect (saturation->getToggleState() && status->getText() == "PENDING" && reset->isEnabled());
                expectEquals (p.getLatencySamples(), latency);
                juce::AudioBuffer<float> audio (2,480);
                juce::MidiBuffer midi;
                audio.clear(); p.processBlock (audio,midi);
                e->refreshMetersNow();
                expect (p.getChain().isTransitioning() && status->getText() == "TRANSITIONING");
                for (int block=0;block<24;++block) { audio.clear(); p.processBlock (audio,midi); }
                e->refreshMetersNow();
                expect (p.getChain().getActiveOrder() == swapped && !p.getChain().isTransitioning());
                expectEquals (status->getText(),juce::String ("ORDER APPLIED"));
                expectEquals (p.getLatencySamples(),latency);
                juce::MemoryBlock state;
                p.getStateInformation (state);
                auto restored = std::make_unique<SynthCatProcessor> (mode);
                restored->setStateInformation (state.getData(),static_cast<int>(state.getSize()));
                expect (restored->getChain().getRequestedOrder() == swapped);
                std::unique_ptr<juce::AudioProcessorEditor> recalled (restored->createEditor());
                auto* recallProcessing=dynamic_cast<juce::TextButton*>(recalled->findChildWithID("processing_mode"));
                expect (recallProcessing != nullptr);
                if (recallProcessing) recallProcessing->onClick();
                auto* recallSat=recalled->findChildWithID("saturation_view");
                auto* recallComp=recalled->findChildWithID("compressor_view");
                expect (recallSat && recallComp && recallComp->getRight() <= recallSat->getX());
                recalled.reset();

                // Outside vertically cancels a drag; a restored order cancels stale gestures.
                saturation->onDragBegin();
                saturation->onDragEnd ({compressor->getX(),e->getHeight()});
                expect (p.getChain().getRequestedOrder() == swapped);
                saturation->onDragBegin();
                p.getChain().requestOrder (defaults);
                saturation->onDragEnd (limiter->getBounds().getCentre());
                expect (p.getChain().getRequestedOrder() == defaults);
                expect (saturation->getRight() <= compressor->getX());
                // Dropping past limiter clamps to the last free slot, never moves an anchor.
                saturation->onDragBegin();
                saturation->onDragEnd (limiter->getBounds().getCentre());
                auto lastFree = defaults;
                lastFree.remove (1); lastFree.insert (defaults.size()-3, "saturation");
                expect (p.getChain().getRequestedOrder() == lastFree);
                expect (p.getChain().getRequestedOrder()[0] == "input_gain");
                expect (p.getChain().getRequestedOrder()[defaults.size()-2] == "output_gain");
                expect (p.getChain().getRequestedOrder()[defaults.size()-1] == "limiter");
                expect (static_cast<bool> (saturation->onKeyboardMove));
                if (saturation->onKeyboardMove)
                {
                    saturation->onKeyboardMove (1);
                    expect (p.getChain().getRequestedOrder() == lastFree);
                    saturation->onKeyboardMove (-1);
                    expect (p.getChain().getRequestedOrder() != lastFree);
                }
                reset->onClick();
                expect (p.getChain().getRequestedOrder() == defaults && !reset->isEnabled());
                compressor->onClick();
                analysis->onClick();
                expect (stereo->isVisible() && stereo->getToggleState() && !compressor->isVisible());
                expect (!status->isVisible() && !reset->isVisible());
                processing->onClick();
                expect (compressor->isVisible() && compressor->getToggleState());
                for (auto size : {juce::Point<int>(880,560),juce::Point<int>(1400,800)})
                {
                    e->setSize (size.x,size.y);
                    for (auto* b : {analysis,processing,static_cast<juce::TextButton*>(saturation),static_cast<juce::TextButton*>(compressor),static_cast<juce::TextButton*>(limiter)})
                        expect (b->isVisible() && !b->getBounds().isEmpty() && e->getLocalBounds().contains (b->getBounds()));
                    expect (!analysis->getBounds().intersects (processing->getBounds()));
                    expect (!limiter->getBounds().intersects (compressor->getBounds()));
                    for (bool showProcessing : {true,false})
                    {
                        if (showProcessing) processing->onClick(); else analysis->onClick();
                        const auto image=e->createComponentSnapshot(e->getLocalBounds(),true,1.0f);
                        expectEquals(image.getWidth(),size.x); expectEquals(image.getHeight(),size.y);
                        if(mode==Mode::selectable)
                            if(const char* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR"))
                            {
                                juce::File folder(juce::String::fromUTF8(dir)); folder.createDirectory();
                                auto file=folder.getChildFile(juce::String(showProcessing?"processing_tabs_":"analysis_tabs_")+juce::String(size.x)+"x"+juce::String(size.y)+".png");
                                file.deleteFile();
                                if(auto stream=file.createOutputStream()) expect(juce::PNGImageFormat().writeImageToStream(image,*stream));
                            }
                    }
                    processing->onClick();
                }
                editor.reset(); p.releaseResources();
            }
        }
    };
    SignalChainEditorTests signalChainEditorTests;
}
