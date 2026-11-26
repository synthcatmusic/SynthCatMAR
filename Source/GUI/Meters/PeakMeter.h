#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "../../DSP/LockFree.h"

namespace synthcat::gui
{
    /** Vertical sample-peak meter with peak hold and a latching clip indicator.
        It displays SAMPLE peak; it does not estimate inter-sample overs (that is the
        True Peak meter's job, added in a later phase). */
    class PeakMeter final : public juce::Component,
                             public juce::SettableTooltipClient,
                             private juce::Timer
    {
    public:
        PeakMeter (synthcat::dsp::AtomicPeak& source, juce::String title);
        ~PeakMeter() override { stopTimer(); }

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override { resetHold(); }

    private:
        static constexpr float kMinDb   = -60.0f;
        static constexpr float kMaxDb   = 6.0f;
        static constexpr int   kTimerHz = 30;

        void timerCallback() override;
        void resetHold();

        synthcat::dsp::AtomicPeak& source;
        juce::String title;

        float  displayDb    = kMinDb;
        float  holdDb       = kMinDb;
        double holdTimeLeft = 0.0;
        bool   clipped      = false;
    };
}
