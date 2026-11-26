#include "PeakMeter.h"
#include "../Theme/Colours.h"

namespace synthcat::gui
{
    namespace t = synthcat::theme;

    PeakMeter::PeakMeter (synthcat::dsp::AtomicPeak& s, juce::String name)
        : source (s), title (std::move (name))
    {
        setTooltip ("Sample-peak meter. Click to reset peak hold and the clip indicator. "
                    "This is sample peak, not true peak.");
        startTimerHz (kTimerHz);
    }

    void PeakMeter::resetHold()
    {
        holdDb = kMinDb;
        holdTimeLeft = 0.0;
        clipped = false;
        repaint();
    }

    void PeakMeter::timerCallback()
    {
        const float peakDb = juce::Decibels::gainToDecibels (source.take(), kMinDb - 20.0f);
        const float dt = 1.0f / (float) kTimerHz;

        displayDb = peakDb > displayDb ? peakDb : juce::jmax (peakDb, displayDb - 30.0f * dt);   // 30 dB/s fall
        displayDb = juce::jlimit (kMinDb, kMaxDb, displayDb);

        if (peakDb >= holdDb)
        {
            holdDb = juce::jmin (peakDb, kMaxDb);
            holdTimeLeft = 1.5;
        }
        else if ((holdTimeLeft -= (double) dt) <= 0.0)
        {
            holdDb = juce::jmax (kMinDb, holdDb - 20.0f * dt);
        }

        if (peakDb >= 0.0f)
            clipped = true;

        repaint();
    }

    void PeakMeter::paint (juce::Graphics& g)
    {
        auto area = getLocalBounds().toFloat();

        auto labelArea = area.removeFromBottom (28.0f);
        auto ledArea   = area.removeFromTop (14.0f).withSizeKeepingCentre (area.getWidth(), 10.0f);
        area.removeFromTop (4.0f);
        area.removeFromBottom (4.0f);

        const auto dbToY = [&] (float db)
        {
            const float norm = juce::jlimit (0.0f, 1.0f, (db - kMinDb) / (kMaxDb - kMinDb));
            return area.getBottom() - norm * area.getHeight();
        };
        const auto dbToProportion = [&] (float db) { return (double) ((dbToY (db) - area.getY()) / area.getHeight()); };

        // clip LED
        g.setColour (clipped ? t::overload : t::track);
        g.fillRoundedRectangle (ledArea, 3.0f);

        // track
        g.setColour (t::track);
        g.fillRoundedRectangle (area, 3.0f);

        // Level bar: the gradient is anchored to the dB scale so colours carry meaning
        // (blue/cyan = safe, orange above -3 dBFS, red at or above 0 dBFS).
        juce::ColourGradient grad (t::overload, 0.0f, area.getY(), t::electricBlue, 0.0f, area.getBottom(), false);
        grad.addColour (dbToProportion (0.0f),   t::overload);
        grad.addColour (dbToProportion (-3.0f),  t::warning);
        grad.addColour (dbToProportion (-18.0f), t::cyan);

        g.saveState();
        g.reduceClipRegion (area.withTop (dbToY (displayDb)).toNearestInt());
        g.setGradientFill (grad);
        g.fillRoundedRectangle (area, 3.0f);
        g.restoreState();

        // scale ticks
        g.setColour (t::textDim.withAlpha (0.6f));
        for (float db : { 0.0f, -6.0f, -12.0f, -24.0f, -48.0f })
        {
            const int y = (int) dbToY (db);
            g.fillRect (area.getX(), (float) y, 5.0f, 1.0f);
            g.fillRect (area.getRight() - 5.0f, (float) y, 5.0f, 1.0f);
        }

        // peak hold line
        if (holdDb > kMinDb)
        {
            g.setColour (holdDb >= 0.0f ? t::overload : t::text);
            g.fillRect (area.getX(), dbToY (holdDb) - 1.0f, area.getWidth(), 2.0f);
        }

        // numeric peak-hold readout + title
        g.setColour (clipped ? t::overload : t::text);
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        const auto readout = holdDb > kMinDb ? juce::String (holdDb, 1) : juce::String ("-inf");
        g.drawText (readout, labelArea.removeFromTop (14.0f), juce::Justification::centred);
        g.setColour (t::textDim);
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.drawText (title, labelArea, juce::Justification::centred);
    }
}
