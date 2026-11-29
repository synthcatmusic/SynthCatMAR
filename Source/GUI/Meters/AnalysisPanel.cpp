#include "AnalysisPanel.h"
#include "../../PluginProcessor.h"
#include "../Theme/Colours.h"
#include <cmath>

namespace synthcat::gui
{
    namespace t = synthcat::theme;
    using synthcat::dsp::AnalysisFrame;

    AnalysisPanel::AnalysisPanel (SynthCatProcessor& p) : processor (p)
    {
        source.setClickingTogglesState (true);
        source.setTooltip ("Switch between pre-chain and post-chain spectrum and stereo readings. No audio changes.");
        source.onClick = [this]
        {
            source.setButtonText (source.getToggleState() ? "PRE" : "POST");
            repaint();
        };
        addAndMakeVisible (source);
        startTimerHz (25);
    }

    void AnalysisPanel::resized()
    {
        source.setBounds (getLocalBounds().reduced (12).removeFromTop (28).removeFromRight (80));
    }

    void AnalysisPanel::timerCallback()
    {
        if (isVisible()) refreshNow();
    }

    void AnalysisPanel::refreshNow()
    {
        if (processor.readAnalysisSnapshot (frame))
            lastFrameMs = juce::Time::getMillisecondCounterHiRes();
        repaint();
    }

    bool AnalysisPanel::hasLiveFrame() const noexcept
    {
        return frame.valid && frame.sampleRate > 0.0
            && juce::Time::getMillisecondCounterHiRes() - lastFrameMs < 500.0;
    }

    void AnalysisPanel::paint (juce::Graphics& g)
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (t::panel);
        g.fillRoundedRectangle (bounds, 8.0f);
        g.setColour (t::panelEdge);
        g.drawRoundedRectangle (bounds.reduced (0.5f), 8.0f, 1.0f);
        auto area = getLocalBounds().reduced (12);
        auto header = area.removeFromTop (34);
        header.removeFromRight (90);
        g.setColour (t::text);
        g.setFont (juce::Font (juce::FontOptions (15.0f)));
        g.drawText ("SPECTRUM  /  4096 FFT", header, juce::Justification::centredLeft);
        auto footer = area.removeFromBottom (22);
        auto stats = area.removeFromBottom (76);
        area.removeFromBottom (8);
        const auto plot = area.withTrimmedLeft (36).withTrimmedBottom (22).toFloat();
        if (plot.getWidth() <= 0.0f || plot.getHeight() <= 0.0f) return;
        g.setColour (t::background);
        g.fillRect (plot);
        const double maxHz = frame.sampleRate > 0.0 ? std::min (20000.0, frame.sampleRate/2.0) : 20000.0;
        const double span = std::log (std::max (maxHz/20.0, 1.001));
        auto xFor = [&](double hz) { return plot.getX() + plot.getWidth()*static_cast<float> (std::log (hz/20.0)/span); };
        auto yFor = [&](double db) { return plot.getY() + plot.getHeight()*static_cast<float> ((6.0-std::clamp (db, -100.0, 6.0))/106.0); };
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        for (int db = 0; db >= -100; db -= 20)
        {
            const auto y = yFor (db);
            g.setColour (t::track); g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (t::textDim); g.drawText (juce::String (db), juce::Rectangle<float> (plot.getX()-35.0f, y-7.0f, 30.0f, 14.0f).toNearestInt(), juce::Justification::centredRight);
        }
        for (int hz : {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000})
        {
            if (hz > maxHz) continue;
            const auto x = xFor (hz);
            g.setColour (t::track); g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (t::textDim);
            const auto label = hz >= 1000 ? juce::String (hz/1000) + "k" : juce::String (hz);
            g.drawText (label, juce::Rectangle<float> (x-17.0f, plot.getBottom()+2.0f, 34.0f, 16.0f).toNearestInt(), juce::Justification::centred);
        }
        const bool live = hasLiveFrame();
        const bool pre = source.getToggleState();
        if (live)
        {
            juce::Graphics::ScopedSaveState saved (g);
            g.reduceClipRegion (plot.toNearestInt());
            for (std::size_t channel = 0; channel < 2; ++channel)
            {
                juce::Path trace;
                bool first = true;
                const auto& bins = frame.spectrum[(pre ? 0u : 2u)+channel];
                for (std::size_t k = 1; k < bins.size(); ++k)
                {
                    const double hz = frame.sampleRate*static_cast<double> (k)/static_cast<double> (AnalysisFrame::fftSize);
                    if (hz < 20.0 || hz > maxHz) continue;
                    const float x = xFor (hz), y = yFor (bins[k]);
                    if (first) { trace.startNewSubPath (x, y); first = false; }
                    else trace.lineTo (x, y);
                }
                g.setColour (channel == 0 ? t::cyan : t::electricBlue);
                g.strokePath (trace, juce::PathStrokeType (1.3f));
            }
        }
        else
        {
            g.setColour (t::textDim);
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            g.drawText (frame.valid ? "Waiting for fresh audio" : "Waiting for a complete analysis frame", plot.toNearestInt(), juce::Justification::centred);
        }

        const auto& stereo = pre ? frame.preStereo : frame.postStereo;
        const int w = stats.getWidth()/3;
        const auto cell = [&](juce::Rectangle<int> r, const juce::String& name, const juce::String& value)
        {
            r = r.reduced (3);
            g.setColour (t::background); g.fillRoundedRectangle (r.toFloat(), 6.0f);
            g.setColour (t::textDim); g.setFont (juce::Font (juce::FontOptions (11.0f)));
            g.drawText (name, r.removeFromTop (23), juce::Justification::centred);
            g.setColour (t::text); g.setFont (juce::Font (juce::FontOptions (22.0f)));
            g.drawText (value, r, juce::Justification::centred);
        };
        cell (stats.removeFromLeft (w), "CORRELATION", live && stereo.correlationValid ? juce::String (stereo.correlation, 2) : "--");
        cell (stats.removeFromLeft (w), "SIDE ENERGY WIDTH", live && stereo.widthValid ? juce::String (100.0*stereo.width, 1)+"%" : "--");
        cell (stats, "BALANCE R-L", live && stereo.balanceValid ? juce::String (stereo.balanceDb, 1)+" dB" : "--");
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.setColour (t::cyan); g.drawText ("L", footer.removeFromLeft (18), juce::Justification::centredLeft);
        g.setColour (t::electricBlue); g.drawText ("R", footer.removeFromLeft (18), juce::Justification::centredLeft);
        g.setColour (t::textDim);
        g.drawText ("Peak dBFS  /  Hann  /  50% overlap  /  Drops: " + juce::String (static_cast<juce::int64> (frame.dropped)), footer, juce::Justification::centredLeft);
    }
}
