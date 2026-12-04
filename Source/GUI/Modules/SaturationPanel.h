#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../Components/HostParameterControl.h"
#include "../../DSP/Saturation/SaturationControls.h"
#include "../../DSP/Saturation/SaturationReferenceTable.h"
#include <array>
#include <atomic>
#include <memory>

namespace synthcat::gui
{
    // Message-thread-only controls and static target-parameter preview.
    class SaturationPanel final : public juce::Component, private juce::Timer
    {
    public:
        explicit SaturationPanel (juce::AudioProcessorValueTreeState&, const std::atomic<unsigned>&);
        ~SaturationPanel() override { stopTimer(); }
        void visibilityChanged() override;
        void resized() override;
        void paint (juce::Graphics&) override;
        void refreshNow();
        // Deterministic offscreen lifecycle checks (not a frame-rate benchmark).
        int previewTimerIntervalMs() const noexcept { return isTimerRunning() ? getTimerInterval() : 0; }

    private:
        using State = juce::AudioProcessorValueTreeState;
        static constexpr std::size_t count = 5;
        State& state;
        const std::atomic<unsigned>& activeFactor;
        HostToggleButton bypass { "BYPASS" }, autoGain { "AUTO GAIN" };
        HostComboBox model, factor;
        std::array<HostSlider, count> knobs;
        std::array<juce::Label, count> labels;
        juce::Label title, modelLabel, factorLabel, note;
        std::unique_ptr<State::ButtonAttachment> bypassAttachment, autoGainAttachment;
        std::unique_ptr<State::ComboBoxAttachment> modelAttachment, factorAttachment;
        std::array<std::unique_ptr<State::SliderAttachment>, count> knobAttachments;
        std::array<float, 9> last {};
        const synthcat::dsp::SaturationReferenceTable& reference = synthcat::dsp::saturationReferenceTable();
        double previewGain = 1.0;
        bool hasPreview = false;
        synthcat::dsp::SaturationFrame frame;
        synthcat::dsp::SaturationModel previewModel = synthcat::dsp::SaturationModel::Tube;
        std::array<double, 9> harmonics {};
        std::array<double, 193> transferCurve {};
        void timerCallback() override;
        juce::Rectangle<int> plotArea;
        double preview (double x) const noexcept;
        void drawPreview (juce::Graphics&);
    };
}
