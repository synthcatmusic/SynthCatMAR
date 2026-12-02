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
#include "GUI/Modules/SignalChainPanel.h"
#include "GUI/Theme/SynthCatLookAndFeel.h"
#include "PluginProcessor.h"

class SynthCatEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SynthCatEditor (SynthCatProcessor&);
    ~SynthCatEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** For tests / screenshots. */
    void refreshMetersNow() { refreshLatencyLabel(); if (signalChainPanel.isVisible()) signalChainPanel.refreshNow(); loudnessPanel.refreshNow(); if (analysisPanel.isVisible()) analysisPanel.refreshNow(); if (saturationPanel.isVisible()) saturationPanel.refreshNow(); if (limiterPanel.isVisible()) limiterPanel.refreshNow(); if (compressorPanel.isVisible()) compressorPanel.refreshNow(); if (transientPanel.isVisible()) transientPanel.refreshNow(); if (multibandPanel && multibandPanel->isVisible()) multibandPanel->refreshNow(); }
    void setSaturationVisible (bool visible);
    void setLimiterVisible (bool visible);
    void setCompressorVisible (bool visible);
    void setTransientVisible (bool visible);
    void setMultibandVisible (bool visible);
    void setAnalysisVisible (bool visible);
    void setSignalChainVisible (bool visible);
    void setStereoViewVisible (bool visible) { analysisPanel.setStereoVisible (visible); }
    bool analysisHasLiveFrame() const noexcept { return analysisPanel.hasLiveFrame(); }

private:
    struct Layout { juce::Rectangle<int> header, left, right, footer; };
    Layout computeLayout() const;
    void applyAnalysisVisible (bool visible);
    void timerCallback() override;
    void refreshLatencyLabel();

    SynthCatProcessor& processor;

    synthcat::gui::SynthCatLookAndFeel lookAndFeel;   // must outlive the child components
    juce::Image logo;

    synthcat::gui::LabelledKnob inputKnob, outputKnob;
    synthcat::gui::PeakMeter    inputMeter, outputMeter;
    synthcat::gui::LoudnessPanel loudnessPanel;
    synthcat::gui::AnalysisPanel analysisPanel;
    juce::TextButton analysisViewButton { "SPECTRUM" };
    synthcat::gui::SaturationPanel saturationPanel;
    juce::TextButton saturationViewButton { "SATURATION" };
    bool saturationVisible = false;
    synthcat::gui::LimiterPanel limiterPanel;
    juce::TextButton limiterViewButton { "LIMITER" };
    bool limiterVisible = false;
    synthcat::gui::CompressorPanel compressorPanel;
    juce::TextButton compressorViewButton { "COMPRESSOR" };
    bool compressorVisible = false;
    synthcat::gui::TransientShaperPanel transientPanel;
    juce::TextButton transientViewButton { "TRANSIENT" };
    bool transientVisible = false;
    std::unique_ptr<synthcat::gui::ThreeBandPanel> multibandPanel;
    juce::TextButton multibandViewButton { "MULTIBAND" };
    synthcat::gui::SignalChainPanel signalChainPanel;
    juce::TextButton signalChainViewButton { "SIGNAL CHAIN" };

    juce::ToggleButton bypassButton { "BYPASS" };
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;

    juce::Label latencyLabel, monitorWarning;
    juce::ComboBox monitorSelector;
    juce::TooltipWindow tooltipWindow { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SynthCatEditor)
};
