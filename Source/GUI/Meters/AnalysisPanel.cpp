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
        source.addItem ("POST", 1);
        source.addItem ("PRE", 2);
        source.addItem ("BOTH", 3);
        source.setSelectedId (1, juce::dontSendNotification);
        source.setTooltip ("PRE or POST; BOTH overlays spectra, stereo values remain POST. No audio changes.");
        source.onChange = [this]
        {
            saveDisplayPreferences();
            history->clear();
            if (scopeButton.getToggleState() && hasLiveFrame())
                history->push (source.getSelectedId() == 2 ? frame.preScope : frame.postScope, lastFrameMs);
            repaint();
        };
        const auto config = processor.analysisConfiguration();
        for (int n : { 1024, 2048, 4096, 8192, 16384, 32768 })
            fftSize.addItem (juce::String (n), n);
        fftSize.setSelectedId (static_cast<int> (config & 0xffffu), juce::dontSendNotification);
        fftSize.setTooltip ("FFT length. Larger windows improve bin spacing but respond more slowly. 8192 and above use 75% overlap; 4096 is recommended for responsive mixing.");
        for (auto type : { synthcat::dsp::AnalysisWindow::Hann, synthcat::dsp::AnalysisWindow::Hamming,
                           synthcat::dsp::AnalysisWindow::BlackmanHarris, synthcat::dsp::AnalysisWindow::Rectangular })
            window.addItem (synthcat::dsp::analysisWindowName (type), 1+static_cast<int> (type));
        window.setSelectedId (1+static_cast<int> (synthcat::dsp::AnalysisWorker::windowFromConfig (config)), juce::dontSendNotification);
        window.setTooltip ("FFT window. Amplitude is normalized for coherent gain; leakage and bandwidth differ. No audio changes.");
        addAndMakeVisible (window);
        smooth.setClickingTogglesState (true);
        smooth.setToggleState ((config & synthcat::dsp::AnalysisWorker::smoothBit) != 0, juce::dontSendNotification);
        smooth.setTooltip ("150 ms exponential averaging of bin power; does not change audio.");
        hold.setClickingTogglesState (true);
        hold.setTooltip ("Show the largest raw spectral value per bin since reset, gap or configuration change.");
        reset.setTooltip ("Reset spectral peak hold on the next analysed frame.");
        auto configure = [this]
        {
            processor.requestAnalysisConfiguration (static_cast<std::uint32_t> (fftSize.getSelectedId()), smooth.getToggleState(),
                static_cast<synthcat::dsp::AnalysisWindow> (window.getSelectedId()-1));
            repaint();
        };
        fftSize.onChange = configure;
        window.onChange = configure;
        smooth.onClick = configure;
        hold.onClick = [this] { saveDisplayPreferences(); repaint(); };
        reset.onClick = [this] { processor.resetAnalysisPeaks(); };
        octave.addItem ("Oct: Off", 1);
        octave.addItem ("Oct: 1/12", 12);
        octave.addItem ("Oct: 1/6", 6);
        octave.addItem ("Oct: 1/3", 3);
        octave.setSelectedId (1, juce::dontSendNotification);
        octave.setTooltip ("Display-only fractional-octave mean of bin powers. Peak hold remains raw.");
        octave.onChange = [this] { saveDisplayPreferences(); repaint(); };
        scopeButton.setClickingTogglesState (true);
        scopeButton.setTooltip ("Switch between spectrum and Mid/Side vectorscope.");
        scopeButton.onClick = [this] { setStereoVisible (scopeButton.getToggleState()); };
        addAndMakeVisible (octave);
        addAndMakeVisible (scopeButton);
        sensitivity.addItem ("Zoom: Auto", 1);
        sensitivity.addItem ("Zoom: x1", 2);
        sensitivity.addItem ("Zoom: x2", 3);
        sensitivity.addItem ("Zoom: x4", 4);
        sensitivity.addItem ("Zoom: x8", 5);
        sensitivity.addItem ("Zoom: x16", 6);
        sensitivity.setSelectedId (1, juce::dontSendNotification);
        sensitivity.setTooltip ("Display gain only; Auto uses recent M/S peak, bounded from x1 to x16.");
        sensitivity.onChange = [this] { saveDisplayPreferences(); repaint(); };
        trails.setClickingTogglesState (true);
        trails.setToggleState (true, juce::dontSendNotification);
        trails.setTooltip ("Fade previous scope snapshots; does not change the audio.");
        trails.onClick = [this] { saveDisplayPreferences(); repaint(); };
        addChildComponent (sensitivity);
        addChildComponent (trails);
        for (juce::Component* c : { static_cast<juce::Component*> (&source), static_cast<juce::Component*> (&fftSize),
                                  static_cast<juce::Component*> (&smooth), static_cast<juce::Component*> (&hold),
                                  static_cast<juce::Component*> (&reset) })
            addAndMakeVisible (c);
        syncPreferences();
        startTimerHz (25);
    }

    void AnalysisPanel::resized()
    {
        auto area = getLocalBounds().reduced (12);
        auto top = area.removeFromTop (28);
        source.setBounds (top.removeFromRight (88));
        top.removeFromRight (6);
        fftSize.setBounds (top.removeFromRight (88));
        top.removeFromRight (6);
        window.setBounds (top.removeFromRight (128));
        area.removeFromTop (6);
        auto controls = area.removeFromTop (28);
        if (scopeButton.getToggleState())
        {
            sensitivity.setBounds (controls.removeFromLeft (112));
            controls.removeFromLeft (6);
            trails.setBounds (controls.removeFromLeft (82));
            controls.removeFromLeft (6);
            scopeButton.setBounds (controls.removeFromLeft (100));
        }
        else
        {
            const int w = std::max (0, std::min (104, (controls.getWidth()-24)/5));
            for (juce::Component* c : { static_cast<juce::Component*> (&smooth), static_cast<juce::Component*> (&hold),
                                       static_cast<juce::Component*> (&reset), static_cast<juce::Component*> (&octave),
                                       static_cast<juce::Component*> (&scopeButton) })
            {
                c->setBounds (controls.removeFromLeft (w));
                controls.removeFromLeft (6);
            }
        }
    }

    void AnalysisPanel::saveDisplayPreferences()
    {
        synthcat::state::DisplayPreferences p;
        p.source = source.getSelectedId(); p.octave = octave.getSelectedId();
        p.zoom = sensitivity.getSelectedId(); p.hold = hold.getToggleState();
        p.trails = trails.getToggleState(); p.scope = scopeButton.getToggleState();
        processor.setDisplayPreferences (p);
    }

    void AnalysisPanel::syncPreferences()
    {
        const auto a = processor.getAnalysisSettings();
        const auto p = a.display;
        fftSize.setSelectedId (a.fftSize, juce::dontSendNotification);
        window.setSelectedId (1+a.window, juce::dontSendNotification);
        smooth.setToggleState (a.smooth, juce::dontSendNotification);
        const bool changedSource = source.getSelectedId() != p.source;
        if (changedSource) history->clear();
        // Re-enable BOTH before restoring a spectrum preference from a scope view.
        if (scopeButton.getToggleState() && !p.scope) applyStereoVisible (false);
        source.setSelectedId (p.source, juce::dontSendNotification);
        octave.setSelectedId (p.octave, juce::dontSendNotification);
        sensitivity.setSelectedId (p.zoom, juce::dontSendNotification);
        hold.setToggleState (p.hold, juce::dontSendNotification);
        trails.setToggleState (p.trails, juce::dontSendNotification);
        if (scopeButton.getToggleState() != p.scope) applyStereoVisible (p.scope);
        else if (p.scope && changedSource && hasLiveFrame())
            history->push (p.source == 2 ? frame.preScope : frame.postScope, lastFrameMs);
    }

    void AnalysisPanel::setStereoVisible (bool visible)
    {
        applyStereoVisible (visible);
        saveDisplayPreferences();
    }

    void AnalysisPanel::applyStereoVisible (bool visible)
    {
        scopeButton.setToggleState (visible, juce::dontSendNotification);
        scopeButton.setButtonText (visible ? "SPECTRUM" : "STEREO");
        smooth.setVisible (!visible); hold.setVisible (!visible);
        reset.setVisible (!visible); octave.setVisible (!visible);
        sensitivity.setVisible (visible); trails.setVisible (visible);
        window.setVisible (!visible);
        if (visible && source.getSelectedId() == 3)
            source.setSelectedId (1, juce::dontSendNotification);
        source.setItemEnabled (3, !visible);
        history->clear();
        if (visible && hasLiveFrame())
            history->push (source.getSelectedId() == 2 ? frame.preScope : frame.postScope, lastFrameMs);
        resized();
        repaint();
    }

    void AnalysisPanel::drawScope (juce::Graphics& g, juce::Rectangle<float> plot, bool live, bool pre)
    {
        g.setColour (t::background); g.fillRect (plot);
        auto gauge = plot.removeFromBottom (38.0f).reduced (16.0f, 4.0f);
        const auto side = std::min (plot.getWidth()-24.0f, plot.getHeight()-24.0f);
        if (side <= 10.0f || gauge.getWidth() <= 0.0f) return;
        const juce::Rectangle<float> square (plot.getCentreX()-side*0.5f, plot.getCentreY()-side*0.5f, side, side);
        const auto cx = square.getCentreX(), cy = square.getCentreY();
        g.setColour (t::track);
        g.drawRect (square, 1.0f);
        g.drawLine (cx, square.getY(), cx, square.getBottom(), 1.0f);
        g.drawLine (square.getX(), cy, square.getRight(), cy, 1.0f);
        g.drawLine (square.getX(), square.getY(), square.getRight(), square.getBottom(), 1.0f);
        g.drawLine (square.getX(), square.getBottom(), square.getRight(), square.getY(), 1.0f);
        g.setColour (t::textDim); g.setFont (juce::Font (juce::FontOptions (10.0f)));
        g.drawText ("MID", juce::Rectangle<float> (cx-30.0f, square.getY()-14.0f, 60.0f, 14.0f).toNearestInt(), juce::Justification::centred);
        g.drawText ("L", juce::Rectangle<float> (square.getX(), square.getY(), 20.0f, 14.0f).toNearestInt(), juce::Justification::centred);
        g.drawText ("R", juce::Rectangle<float> (square.getRight()-20.0f, square.getY(), 20.0f, 14.0f).toNearestInt(), juce::Justification::centred);
        g.drawText ("SIDE", juce::Rectangle<float> (cx-30.0f, square.getBottom()+1.0f, 60.0f, 14.0f).toNearestInt(), juce::Justification::centred);
        const auto& trace = pre ? frame.preScope : frame.postScope;
        const double now = juce::Time::getMillisecondCounterHiRes();
        const int zoom = sensitivity.getSelectedId();
        // Keep the latest frame visible until the normal stale timeout, even at large FFT sizes.
        const float gain = zoom <= 1 ? history->autoGain (std::min (now, lastFrameMs+349.0))
                                     : static_cast<float> (1u << (zoom-2));
        std::size_t outside = 0;
        if (live)
        {
            juce::Graphics::ScopedSaveState saved (g);
            g.reduceClipRegion (square.toNearestInt());
            const auto drawTrace = [&](const synthcat::dsp::ScopeTrace& points, float alpha, bool current)
            {
                g.setColour (t::cyan.withAlpha (alpha));
                for (std::size_t i = 0; i < points.count; ++i)
                {
                    const auto p = points.points[i];
                    const float x = p.side*gain, y = p.mid*gain;
                    if (!std::isfinite (x) || !std::isfinite (y) || std::abs (x) > 1.0f || std::abs (y) > 1.0f)
                    {
                        if (current) ++outside;
                        continue;
                    }
                    g.fillEllipse (cx+x*side*0.5f-1.0f, cy-y*side*0.5f-1.0f, 2.0f, 2.0f);
                }
            };
            if (trails.getToggleState())
                for (std::size_t i = 0; i+1 < history->size(); ++i)
                {
                    const auto& e = history->at (i);
                    const auto alpha = synthcat::dsp::ScopeHistory::opacity (now-e.timeMs);
                    if (alpha > 0.0f) drawTrace (e.trace, alpha, false);
                }
            drawTrace (trace, 0.65f, true);
        }
        else
        {
            g.setColour (t::textDim);
            g.drawText ("Waiting for audio", square.toNearestInt(), juce::Justification::centred);
        }
        if (outside != 0)
        {
            g.setColour (t::warning);
            g.drawText ("Points outside scale: " + juce::String (static_cast<juce::int64> (outside)), plot.toNearestInt(), juce::Justification::topRight);
        }
        const auto& stereo = pre ? frame.preStereo : frame.postStereo;
        // Put status labels beside the square when space allows; do not distort M/S aspect.
        if (square.getX()-plot.getX() >= 95.0f)
        {
            auto info = plot.withRight (square.getX()-6.0f).reduced (6.0f).toNearestInt();
            g.setColour (t::textDim);
            g.drawText (juce::String (zoom <= 1 ? "AUTO x" : "ZOOM x") + juce::String (gain, 1),
                        info.removeFromTop (18), juce::Justification::centredLeft);
            if (live && stereo.correlationValid && stereo.correlation < 0.0)
            {
                g.setColour (t::warning);
                g.drawFittedText ("MONO CHECK", info.removeFromTop (26), juce::Justification::centredLeft, 2);
            }
        }
        auto bar = gauge.removeFromTop (10.0f);
        g.setColour (t::track); g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (t::textDim);
        g.drawVerticalLine (juce::roundToInt (bar.getCentreX()), bar.getY(), bar.getBottom());
        if (live && stereo.correlationValid)
        {
            const float x = bar.getCentreX()+static_cast<float> (stereo.correlation)*bar.getWidth()*0.5f;
            g.setColour (stereo.correlation < 0.0 ? t::warning : t::cyan);
            g.fillEllipse (std::clamp (x-4.0f, bar.getX(), bar.getRight()-8.0f), bar.getY()+1.0f, 8.0f, 8.0f);
        }
        g.setColour (t::textDim);
        g.drawText ("-1", gauge.toNearestInt(), juce::Justification::centredLeft);
        g.drawText ("0", gauge.toNearestInt(), juce::Justification::centred);
        g.drawText ("+1", gauge.toNearestInt(), juce::Justification::centredRight);
    }

    void AnalysisPanel::timerCallback()
    {
        if (isVisible()) refreshNow();
    }

    void AnalysisPanel::refreshNow()
    {
        syncPreferences();
        const auto oldEnd = frame.endPosition;
        const auto oldDrops = frame.dropped;
        const auto oldLength = frame.length;
        const auto oldRate = frame.sampleRate;
        const bool oldSmooth = frame.smoothed;
        const auto oldWindow = frame.window;
        const bool fresh = processor.readAnalysisSnapshot (frame);
        if (fresh)
        {
            lastFrameMs = juce::Time::getMillisecondCounterHiRes();
            if (!frame.valid || frame.endPosition <= oldEnd || frame.dropped != oldDrops
                || frame.length != oldLength || frame.sampleRate != oldRate || frame.smoothed != oldSmooth || frame.window != oldWindow)
                history->clear();
            if (scopeButton.getToggleState() && hasLiveFrame())
                history->push (source.getSelectedId() == 2 ? frame.preScope : frame.postScope, lastFrameMs);
        }
        if (!hasLiveFrame()) history->clear();
        repaint();
    }

    bool AnalysisPanel::hasLiveFrame() const noexcept
    {
        const auto config = processor.analysisConfiguration();
        return frame.valid && frame.sampleRate > 0.0 && frame.length == (config & 0xffffu)
            && frame.smoothed == ((config & synthcat::dsp::AnalysisWorker::smoothBit) != 0)
            && frame.window == synthcat::dsp::AnalysisWorker::windowFromConfig (config)
            && juce::Time::getMillisecondCounterHiRes() - lastFrameMs
                < std::max (500.0, 100.0 + 1000.0*frame.length/frame.sampleRate);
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
        header.removeFromRight (scopeButton.getToggleState() ? 188 : 322);
        area.removeFromTop (34);
        g.setColour (t::text);
        g.setFont (juce::Font (juce::FontOptions (15.0f)));
        const bool stereoView = scopeButton.getToggleState();
        const auto rate = processor.getSampleRate();
        const auto length = processor.analysisConfiguration() & 0xffffu;
        const double binHz = rate > 0.0 && length != 0 ? rate/static_cast<double> (length) : 0.0;
        g.drawFittedText (stereoView ? juce::String ("STEREO / MID-SIDE") :
                    juce::String ("SPECTRUM / BIN ") + (binHz > 0.0 ? juce::String (binHz, 2)+" Hz" : "--"),
                    header, juce::Justification::centredLeft, 1, 0.65f);
        auto footer = area.removeFromBottom (22);
        auto stats = area.removeFromBottom (76);
        area.removeFromBottom (8);
        const auto plot = area.withTrimmedLeft (36).withTrimmedBottom (22).toFloat();
        if (plot.getWidth() <= 0.0f || plot.getHeight() <= 0.0f) return;
        const bool live = hasLiveFrame();
        const bool pre = source.getSelectedId() == 2;
        const bool both = source.getSelectedId() == 3 && !stereoView;
        if (stereoView)
            drawScope (g, area.toFloat(), live, pre);
        else
        {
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
        // A missing bin centre is not a measurement of silence.
        if (binHz > 20.0)
        {
            const float width = std::clamp (xFor (std::min (binHz, maxHz))-plot.getX(), 0.0f, plot.getWidth());
            const auto missing = plot.withWidth (width);
            g.setColour (t::textDim.withAlpha (0.14f)); g.fillRect (missing);
            if (width > 44.0f)
            {
                g.setColour (t::textDim);
                g.drawText ("NO BIN", missing.toNearestInt(), juce::Justification::centred);
            }
        }
        if (live)
        {
            juce::Graphics::ScopedSaveState saved (g);
            g.reduceClipRegion (plot.toNearestInt());
            for (std::size_t line = 0; line < (both ? 4u : 2u); ++line)
            {
                const auto channel = line%2;
                const auto idx = both ? line : (pre ? 0u : 2u)+channel;
                const auto colour = both && idx < 2
                    ? (channel == 0 ? t::warning : juce::Colour (0xffdb9bff))
                    : (channel == 0 ? t::cyan : t::electricBlue);
                auto draw = [&](const auto& bins, bool held)
                {
                    const int divisions = held || octave.getSelectedId() == 1 ? 0 : octave.getSelectedId();
                    if (divisions > 0) octaveSmoother.prepare (bins.data(), frame.length/2+1, divisions);
                    juce::Path trace;
                    bool first = true;
                    // Group bins sharing a screen column by maximum, preserving narrow peaks.
                    int previousColumn = -1;
                    float bestY = 0.0f;
                    auto emit = [&](int column, float y)
                    {
                        const auto x = plot.getX() + static_cast<float> (column);
                        if (first) { trace.startNewSubPath (x, y); first = false; }
                        else trace.lineTo (x, y);
                    };
                    for (std::size_t k = 1; k <= frame.length/2; ++k)
                    {
                        const double hz = frame.sampleRate*static_cast<double> (k)/static_cast<double> (frame.length);
                        if (hz < 20.0 || hz > maxHz) continue;
                        const int column = juce::roundToInt (xFor (hz)-plot.getX());
                        const float y = yFor (divisions > 0 ? octaveSmoother.value (k) : bins[k]);
                        if (column != previousColumn)
                        {
                            if (previousColumn >= 0) emit (previousColumn, bestY);
                            previousColumn = column; bestY = y;
                        }
                        else bestY = std::min (bestY, y);
                    }
                    if (previousColumn >= 0) emit (previousColumn, bestY);
                    g.setColour (colour.withAlpha (held ? 0.43f : 1.0f));
                    g.strokePath (trace, juce::PathStrokeType (held ? 1.0f : 1.3f));
                };
                if (hold.getToggleState()) draw (frame.peak[idx], true);
                draw (frame.spectrum[idx], false);
            }
        }
        else
        {
            g.setColour (t::textDim);
            g.setFont (juce::Font (juce::FontOptions (14.0f)));
            g.drawText (frame.valid ? "Waiting for fresh audio" : "Waiting for a complete analysis frame", plot.toNearestInt(), juce::Justification::centred);
        }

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
        cell (stats.removeFromLeft (w), both ? "POST CORRELATION" : "CORRELATION", live && stereo.correlationValid ? juce::String (stereo.correlation, 2) : "--");
        cell (stats.removeFromLeft (w), both ? "POST WIDTH" : "SIDE ENERGY WIDTH", live && stereo.widthValid ? juce::String (100.0*stereo.width, 1)+"%" : "--");
        cell (stats, both ? "POST BALANCE R-L" : "BALANCE R-L", live && stereo.balanceValid ? juce::String (stereo.balanceDb, 1)+" dB" : "--");
        g.setFont (juce::Font (juce::FontOptions (10.0f)));
        if (stereoView)
        {
            g.setColour (t::textDim);
            const auto note = live && stereo.correlationValid && stereo.correlation < 0.0
                ? juce::String ("MONO CHECK / ") : juce::String();
            if (note.isNotEmpty()) g.setColour (t::warning);
            g.drawFittedText (note + "M/S display zoom / Drops: "
                        + juce::String (static_cast<juce::int64> (processor.analysisDroppedSamples())), footer, juce::Justification::centredLeft, 1);
            return;
        }
        if (both)
        {
            g.setColour (t::warning); g.drawText ("PRE L", footer.removeFromLeft (37), juce::Justification::centredLeft);
            g.setColour (juce::Colour (0xffdb9bff)); g.drawText ("PRE R", footer.removeFromLeft (37), juce::Justification::centredLeft);
        }
        g.setColour (t::cyan); g.drawText (both ? "POST L" : "L", footer.removeFromLeft (both ? 43 : 18), juce::Justification::centredLeft);
        g.setColour (t::electricBlue); g.drawText (both ? "POST R" : "R", footer.removeFromLeft (both ? 43 : 18), juce::Justification::centredLeft);
        g.setColour (t::textDim);
        g.drawText (juce::String (smooth.getToggleState() ? "Avg dBFS" : "Peak dBFS")
                    + " / " + juce::String (synthcat::dsp::analysisWindowName (synthcat::dsp::AnalysisWorker::windowFromConfig (processor.analysisConfiguration())))
                    + " / " + juce::String (static_cast<int> (synthcat::dsp::analysisOverlapPercent (processor.analysisConfiguration() & 0xffffu)))
                    + "% overlap / Drops: " + juce::String (static_cast<juce::int64> (processor.analysisDroppedSamples()))
                    + (hold.getToggleState() ? " / Hold raw" : ""), footer, juce::Justification::centredLeft);
    }
}
