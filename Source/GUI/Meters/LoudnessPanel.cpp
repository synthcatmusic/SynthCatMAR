#include "LoudnessPanel.h"

#include <cmath>
#include "../../Parameters.h"
#include "../../PluginProcessor.h"
#include "../Theme/Colours.h"

namespace synthcat::gui
{
    namespace t = synthcat::theme;
    namespace pid = synthcat::params::id;
    using synthcat::dsp::LoudnessHistory;

    namespace
    {
        juce::Font font (float size, bool bold = false)
        {
            auto o = juce::FontOptions (size);
            return juce::Font (bold ? o.withStyle ("Bold") : o);
        }

        /** One decimal at most (EBU Tech 3341 sec. 2.8). "--" = window not filled yet, "-inf" = silence. */
        juce::String number (float v, bool valid, int decimals = 1)
        {
            if (! valid)            return "--";
            if (! std::isfinite (v)) return "-inf";
            return juce::String (v, decimals);
        }

        juce::Colour peakColour (float db, float threshold)
        {
            if (std::isfinite (db) && db >= threshold) return t::overload;
            if (std::isfinite (db) && db > -1.0f)      return t::warning;
            return t::text;
        }
    }

    LoudnessPanel::LoudnessPanel (SynthCatProcessor& p)
        : metering (p.getMetering()),
          overKnob (p.apvts, pid::meterOverThreshold, "OVER THRESHOLD",
                    "Level (dBFS / dBTP) at or above which a sample over or an inter-sample over is counted. 0.0 = digital full scale. Counting only; the audio is never changed."),
          autoResetAttachment (p.apvts, pid::meterAutoReset, autoResetButton)
    {
        points.resize ((size_t) LoudnessHistory::kCapacity);
        historyScratch.resize (points.size());

        resetButton.setTooltip ("Resets integrated loudness, loudness range, maxima, peak holds, clip counters and the history graph together.");
        resetButton.onClick = [this] { metering.requestReset(); };
        resetButton.setColour (juce::TextButton::buttonColourId, t::track);
        resetButton.setColour (juce::TextButton::textColourOffId, t::text);
        autoResetButton.setComponentID(pid::meterAutoReset);
        autoResetButton.setTooltip ("Resets the measurement automatically each time the host starts playback.");

        addAndMakeVisible (resetButton);
        addAndMakeVisible (autoResetButton);
        addAndMakeVisible (overKnob);
        startTimerHz (20);
    }

    void LoudnessPanel::timerCallback()
    {
        metering.readSnapshot (snapshot);
        if (const auto count = metering.getHistory().copyLatest (historyScratch.data(), (int) historyScratch.size()); count >= 0)
        {
            points.swap (historyScratch);
            numPoints = count;
        }
        repaint();
    }

    void LoudnessPanel::resized()
    {
        auto area = getLocalBounds().toFloat().reduced (12.0f);

        auto controls = area.removeFromBottom (98.0f);
        auto c = controls.toNearestInt();
        resetButton.setBounds (c.withWidth (96).reduced (0, 30));
        autoResetButton.setBounds (c.withTrimmedLeft (108).withWidth (190).reduced (0, 34));
        overKnob.setBounds (c.removeFromRight (150));
        area.removeFromBottom (6.0f);

        statsArea = area.removeFromBottom (2.0f * 54.0f + 6.0f);                      // two rows of 54 px cells
        area.removeFromBottom (6.0f);
        readoutArea = area.removeFromTop (juce::jlimit (64.0f, 96.0f, area.getHeight() * 0.30f));
        area.removeFromTop (6.0f);
        historyArea = area;
    }

    void LoudnessPanel::drawReadout (juce::Graphics& g, juce::Rectangle<float> a, const juce::String& title, const juce::String& value,
                                     const juce::String& unit, const juce::String& detail, juce::Colour valueColour, float valueHeight) const
    {
        g.setColour (t::background.withAlpha (0.55f));
        g.fillRoundedRectangle (a, 6.0f);

        auto inner = a.reduced (8.0f, 4.0f);
        g.setColour (t::textDim);
        g.setFont (font (10.5f, true));
        g.drawText (title, inner.removeFromTop (14.0f), juce::Justification::centredLeft);

        auto bottom = inner.removeFromBottom (13.0f);
        g.setFont (font (10.0f));
        g.drawText (detail, bottom, juce::Justification::centredLeft);

        valueHeight = juce::jmin (valueHeight, inner.getHeight() * 0.95f);
        g.setColour (valueColour);
        g.setFont (font (valueHeight, true));
        g.drawText (value, inner, juce::Justification::centredLeft);

        g.setColour (t::textDim);
        g.setFont (font (11.0f));
        g.drawText (unit, inner, juce::Justification::centredRight);
    }

    void LoudnessPanel::drawHistory (juce::Graphics& g, juce::Rectangle<float> a) const
    {
        g.setColour (t::background.withAlpha (0.55f));
        g.fillRoundedRectangle (a, 6.0f);

        auto plot = a.reduced (34.0f, 8.0f);
        plot.removeFromRight (-22.0f);
        constexpr float topDb = 0.0f, bottomDb = -60.0f;
        const auto yOf = [&] (float db) { return plot.getBottom() - (juce::jlimit (bottomDb, topDb, db) - bottomDb) / (topDb - bottomDb) * plot.getHeight(); };

        g.setFont (font (9.5f));
        for (int db = 0; db >= -60; db -= 10)
        {
            const float y = yOf ((float) db);
            g.setColour (t::panelEdge.withAlpha (db == -23 ? 0.0f : 0.8f));
            g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
            g.setColour (t::textDim);
            g.drawText (juce::String (db), juce::Rectangle<float> (a.getX() + 2.0f, y - 6.0f, 28.0f, 12.0f), juce::Justification::centredRight);
        }

        // EBU R 128 reference level, for orientation only (target profiles arrive in a later phase)
        g.setColour (t::textDim.withAlpha (0.6f));
        const float yRef = yOf (-23.0f);
        for (float x = plot.getX(); x < plot.getRight(); x += 8.0f)
            g.fillRect (x, yRef, 4.0f, 1.0f);

        // The time axis adapts: at least the last 60 s are shown, growing up to the 10 minutes that are stored.
        const int window = juce::jlimit (600, LoudnessHistory::kCapacity, numPoints);
        const int windowSeconds = window / (int) LoudnessHistory::kPointsPerSecond;

        g.setColour (t::textDim);
        g.drawText ("LUFS", juce::Rectangle<float> (plot.getRight() - 40.0f, plot.getY() + 1.0f, 40.0f, 12.0f), juce::Justification::centredRight);
        g.drawText (windowSeconds < 120 ? "last " + juce::String (windowSeconds) + " s" : "last " + juce::String (windowSeconds / 60) + " min",
                    juce::Rectangle<float> (plot.getRight() - 120.0f, a.getBottom() - 13.0f, 120.0f, 12.0f), juce::Justification::centredRight);

        if (numPoints < 2)
        {
            g.setColour (t::textDim);
            g.setFont (font (12.0f));
            g.drawText ("waiting for audio...", plot, juce::Justification::centred);
            return;
        }

        const int shown = numPoints;

        const auto buildPath = [&] (float LoudnessHistory::Point::*member)
        {
            juce::Path path;
            bool started = false;
            for (int i = 0; i < shown; ++i)
            {
                const float x = plot.getRight() - plot.getWidth() * (float) (shown - 1 - i) / (float) (window - 1);   // newest point at the right edge
                const float y = yOf (points[(size_t) i].*member);
                if (! started) { path.startNewSubPath (x, y); started = true; } else path.lineTo (x, y);
            }
            return path;
        };

        g.saveState();
        g.reduceClipRegion (plot.toNearestInt().expanded (0, 2));
        g.setColour (t::cyan.withAlpha (0.55f));
        g.strokePath (buildPath (&LoudnessHistory::Point::momentary), juce::PathStrokeType (1.0f));
        g.setColour (t::electricBlue);
        g.strokePath (buildPath (&LoudnessHistory::Point::shortTerm), juce::PathStrokeType (2.0f));
        g.restoreState();

        if (snapshot.integratedValid && std::isfinite (snapshot.integratedLufs))
        {
            g.setColour (t::text.withAlpha (0.85f));
            g.fillRect (plot.getX(), yOf (snapshot.integratedLufs), plot.getWidth(), 1.0f);
        }

        // legend
        g.setFont (font (9.5f));
        float lx = plot.getX() + 6.0f;
        const auto legend = [&] (juce::Colour c, const juce::String& text, float w)
        {
            g.setColour (c); g.fillRect (lx, plot.getY() + 5.0f, 10.0f, 2.0f);
            g.setColour (t::textDim); g.drawText (text, juce::Rectangle<float> (lx + 13.0f, plot.getY(), w, 12.0f), juce::Justification::centredLeft);
            lx += w + 18.0f;
        };
        legend (t::cyan.withAlpha (0.8f), "MOMENTARY", 62.0f);
        legend (t::electricBlue, "SHORT-TERM", 62.0f);
        legend (t::text, "INTEGRATED", 62.0f);
    }

    void LoudnessPanel::paint (juce::Graphics& g)
    {
        const auto& s = snapshot;
        const bool have = s.sequence > 0;

        g.setColour (t::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
        g.setColour (t::panelEdge);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);

        // ---- big loudness read-outs ---------------------------------------------------------------------
        auto row = readoutArea;
        const float gap = 6.0f, w = (row.getWidth() - 3.0f * gap) / 4.0f;
        const float vh = juce::jlimit (18.0f, 34.0f, row.getHeight() * 0.42f);
        const auto cell = [&] { auto c = row.removeFromLeft (w); row.removeFromLeft (gap); return c; };

        auto integratedDetail = juce::String();
        if (have)
            integratedDetail = s.integratedGateExact ? "measured " + juce::String ((int) s.elapsedSeconds) + " s"
                                                    : juce::String ("approx. (gate capacity)");
        drawReadout (g, cell(), "INTEGRATED", number (s.integratedLufs, have && s.integratedValid), "LUFS",
                     integratedDetail, t::cyan, vh);
        drawReadout (g, cell(), "SHORT-TERM  3 s", number (s.shortTermLufs, have && s.shortTermValid), "LUFS",
                     "max " + number (s.shortTermMaxLufs, have && s.shortTermValid), t::text, vh);
        drawReadout (g, cell(), "MOMENTARY  400 ms", number (s.momentaryLufs, have && s.momentaryValid), "LUFS",
                     "max " + number (s.momentaryMaxLufs, have && s.momentaryValid), t::text, vh);
        drawReadout (g, cell(), "LOUDNESS RANGE", number (s.loudnessRangeLu, have && s.rangeValid), "LU",
                     have && s.rangeValid && ! s.rangeStable ? "settling (< 60 s)" : "EBU Tech 3342", t::text, vh);

        drawHistory (g, historyArea);

        // ---- peaks / levels / clipping ----------------------------------------------------------------
        auto stats = statsArea;
        const auto rowTop = stats.removeFromTop ((stats.getHeight() - gap) * 0.5f);
        stats.removeFromTop (gap);
        const float sw = (rowTop.getWidth() - 3.0f * gap) / 4.0f;

        const float thr = s.overThresholdDb;
        const auto statCell = [&] (juce::Rectangle<float>& r) { auto c = r.removeFromLeft (sw); r.removeFromLeft (gap); return c; };
        const bool st = have && s.numChannels >= 1;
        const bool stereo = have && s.numChannels >= 2;
        const auto lr = [&] (float a, float b) { return number (a, st) + (stereo ? "  " + number (b, st) : juce::String()); };

        auto r1 = rowTop;
        drawReadout (g, statCell (r1), "TRUE PEAK  L / R", lr (s.truePeakHoldDb[0], s.truePeakHoldDb[1]), "dBTP", "hold since reset",
                     peakColour (juce::jmax (s.truePeakHoldDb[0], stereo ? s.truePeakHoldDb[1] : -200.0f), thr), 18.0f);
        drawReadout (g, statCell (r1), "SAMPLE PEAK  L / R", lr (s.samplePeakHoldDb[0], s.samplePeakHoldDb[1]), "dBFS", "hold since reset",
                     peakColour (juce::jmax (s.samplePeakHoldDb[0], stereo ? s.samplePeakHoldDb[1] : -200.0f), thr), 18.0f);
        drawReadout (g, statCell (r1), "RMS  3 s", number (s.rms3sDb, have && s.shortTermValid), "dBFS",
                     "since reset " + number (s.rmsIntegratedDb, have && std::isfinite (s.rmsIntegratedDb)), t::text, 18.0f);
        drawReadout (g, statCell (r1), "CREST FACTOR  3 s", number (s.crest3sDb, have && s.crest3sValid), "dB",
                     "since reset " + number (s.crestIntegratedDb, have && s.crestIntegratedValid), t::text, 18.0f);

        auto r2 = stats;
        const auto clipText = [&] (const uint64_t* v) { return juce::String ((juce::int64) v[0]) + (stereo ? "  " + juce::String ((juce::int64) v[1]) : juce::String()); };
        const bool anyClip = have && (s.clipEvents[0] + s.clipEvents[1] > 0);
        const bool anyIsp  = have && (s.interSampleOverEvents[0] + s.interSampleOverEvents[1] > 0);
        drawReadout (g, statCell (r2), "CLIP EVENTS  L / R", have ? clipText (s.clipEvents) : "--", "",
                     "runs >= " + juce::String (thr, 1) + " dBFS", anyClip ? t::overload : t::text, 18.0f);
        drawReadout (g, statCell (r2), "CLIPPED  L / R", have ? clipText (s.clippedSamples) : "--", "",
                     "samples at / above", anyClip ? t::overload : t::text, 18.0f);
        drawReadout (g, statCell (r2), "ISP OVERS  L / R", have ? clipText (s.interSampleOverEvents) : "--", "",
                     "inter-sample events", anyIsp ? t::warning : t::text, 18.0f);
        drawReadout (g, statCell (r2), "MEASUREMENT", have ? juce::String (s.elapsedSeconds, 1) : "--", "s",
                     (s.numChannels == 1 ? "BS.1770 / R 128 mono" : "BS.1770 / R 128 stereo"), t::text, 18.0f);
    }
}
