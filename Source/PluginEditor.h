#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "GUI/Components/LabelledKnob.h"
#include "GUI/Meters/LoudnessPanel.h"
#include "GUI/Meters/AnalysisPanel.h"
#include "GUI/Meters/PeakMeter.h"
#include "GUI/Modules/SaturationPanel.h"
#include "GUI/Modules/LimiterPanel.h"
#include "GUI/Modules/CompressorPanel.h"
#include "GUI/Modules/TransientShaperPanel.h"
#include "GUI/Modules/ThreeBandPanel.h"
#include "GUI/Components/NavigationTab.h"
#include "GUI/Components/TabStripLayout.h"
#include "GUI/Theme/SynthCatLookAndFeel.h"
#include "PluginProcessor.h"
#include "GUI/Modules/EQPanel.h"

class SynthCatEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SynthCatEditor (SynthCatProcessor&);
    ~SynthCatEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    int getControlParameterIndex(juce::Component&) override;
    bool replayEdit(bool redo);
    void refreshHistoryButtons();

    /** For tests / screenshots. */
    void refreshMetersNow() { refreshHistoryButtons(); refreshLatencyLabel(); refreshNavigation(); loudnessPanel.refreshNow(); if (analysisPanel.isVisible()) analysisPanel.refreshNow(); if (saturationPanel.isVisible()) saturationPanel.refreshNow(); if (limiterPanel.isVisible()) limiterPanel.refreshNow(); if (compressorPanel.isVisible()) compressorPanel.refreshNow(); if (transientPanel.isVisible()) transientPanel.refreshNow(); if (multibandPanel && multibandPanel->isVisible()) multibandPanel->refreshNow(); if (eqPanel && eqPanel->isVisible()) eqPanel->refreshNow(); }
    void setSaturationVisible (bool visible);
    void setLimiterVisible (bool visible);
    void setCompressorVisible (bool visible);
    void setTransientVisible (bool visible);
    void setMultibandVisible (bool visible);
    void setEQVisible (bool visible);
    void setAnalysisVisible (bool visible);
    void setStereoViewVisible (bool visible);
    bool analysisHasLiveFrame() const noexcept { return analysisPanel.hasLiveFrame(); }

private:
    struct Layout { juce::Rectangle<int> header, left, right, footer; };
    Layout computeLayout() const;
    void showMode (bool processing);
    void selectProcessing (const juce::String& id);
    void selectAnalysis (int index);
    void updateViews();
    void refreshNavigation();
    void layoutTabs (bool revealSelected = true);
    void scrollTabs (int delta);
    synthcat::gui::NavigationTab* tabFor (const juce::String& id);
    void beginTabDrag (const juce::String& id);
    void updateTabDrag (juce::Point<int> position);
    void endTabDrag (juce::Point<int> position);
    void cancelTabDrag();
    void moveTab (const juce::String& id, int target);
    void moveTabBy (const juce::String& id, int delta);
    void resetOrder();
    juce::StringArray freeOrder (const juce::StringArray& order) const;
    void timerCallback() override;
    void refreshLatencyLabel();

    SynthCatProcessor& processor;

    synthcat::gui::SynthCatLookAndFeel lookAndFeel;   // must outlive the child components
    juce::Image logo;

    synthcat::gui::LabelledKnob inputKnob, outputKnob;
    synthcat::gui::PeakMeter    inputMeter, outputMeter;
    synthcat::gui::LoudnessPanel loudnessPanel;
    synthcat::gui::AnalysisPanel analysisPanel;
    synthcat::gui::SaturationPanel saturationPanel;
    synthcat::gui::LimiterPanel limiterPanel;
    synthcat::gui::CompressorPanel compressorPanel;
    synthcat::gui::TransientShaperPanel transientPanel;
    std::unique_ptr<synthcat::gui::ThreeBandPanel> multibandPanel;
    std::unique_ptr<synthcat::gui::EQPanel> eqPanel;

    synthcat::gui::NavigationTab loudnessTab { "LOUDNESS", "LUFS" }, spectrumTab { "SPECTRUM", "FFT" }, stereoTab { "STEREO", "STEREO" };
    synthcat::gui::NavigationTab saturationTab { "SATURATION", "SAT", true }, compressorTab { "COMPRESSOR", "COMP", true },
        transientTab { "TRANSIENT", "TRANS", true }, multibandTab { "MULTIBAND", "MB", true }, limiterTab { "LIMITER", "LIM", false, true };
    synthcat::gui::NavigationTab eqTab { "EQUALIZER", "EQ", true };
    juce::TextButton tabsBack { "<" }, tabsForward { ">" };
    int processingFirst = 0, analysisFirst = 0;
    juce::TextButton analysisModeButton { "ANALYSIS" }, processingModeButton { "PROCESSING" };
    juce::String selectedProcessing { "saturation" };
    juce::StringArray requestedOrder, dragOrder;
    juce::String draggedId;
    juce::Rectangle<int> tabBounds;
    int dragTarget = -1;
    bool processingMode = false;
    juce::Label routingStatus;
    juce::TextButton resetOrderButton { "RESET ORDER" };

    juce::TextButton undoButton { juce::String::fromUTF8("\xe2\x86\xb6") }, redoButton { juce::String::fromUTF8("\xe2\x86\xb7") };
    synthcat::gui::HostToggleButton bypassButton { "BYPASS" };
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;

    juce::Label latencyLabel, monitorWarning;
    juce::ComboBox monitorSelector;
    juce::TooltipWindow tooltipWindow { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthCatEditor)
};
