#include "SaturationPanel.h"
#include "../../Parameters.h"
#include "../Theme/Colours.h"
#include <cmath>

namespace synthcat::gui
{
    namespace pid = synthcat::params::id;
    namespace t = synthcat::theme;
    namespace
    {
        constexpr std::array<const char*, 5> ids { pid::saturationDrive, pid::saturationMix,
            pid::saturationCharacter, pid::saturationIntensity, pid::saturationOutput };
        constexpr std::array<const char*, 5> names { "DRIVE (dB)", "MIX (%)", "CHARACTER (%)", "INTENSITY (%)", "OUTPUT (dB)" };
        constexpr std::array<const char*, 5> tips {
            "Input drive before the nonlinear transfer.",
            "Linear mix between aligned dry and wet signals.",
            "Morph toward the adjacent model in the Tube / Tape / Transformer / Clean cycle.",
            "Amount of nonlinear residual; 0% is linear before wet filtering.",
            "Output gain applied to the combined dry and wet signal."
        };
        constexpr double pi = 3.14159265358979323846;
        void setupLabel (juce::Label& l, const juce::String& text, bool strong = false)
        {
            l.setText (text, juce::dontSendNotification);
            l.setJustificationType (juce::Justification::centredLeft);
            l.setFont (juce::Font (juce::FontOptions (strong ? 15.0f : 11.0f)));
            l.setColour (juce::Label::textColourId, strong ? t::text : t::textDim);
            l.setInterceptsMouseClicks (false, false);
        }
    }

    SaturationPanel::SaturationPanel (State& s, const std::atomic<unsigned>& active)
        : state (s), activeFactor (active)
    {
        setComponentID ("saturation_panel");
        setupLabel (title, "HARMONIC SATURATION", true);
        setupLabel (modelLabel, "MODEL");
        setupLabel (factorLabel, "OVERSAMPLING");
        factorLabel.setComponentID ("saturation_factor_status");
        setupLabel (note, "Reference preview only - not live audio. DC filter and oversampling omitted.");
        bypass.setComponentID (pid::saturationBypass);
        bypass.setTooltip ("When enabled, bypasses saturation with a latency-aligned transition.");
        model.setComponentID (pid::saturationModel);
        model.setTooltip ("Choose the mathematical saturation model.");
        model.addItemList (juce::StringArray { "Tube", "Tape", "Transformer", "Clean" }, 1);
        factor.setComponentID (pid::saturationFactor);
        factor.setTooltip ("Requested factor. Takes effect the next time the host prepares the plugin; not a live switch.");
        factor.addItemList (juce::StringArray { "2x", "4x", "8x" }, 1);
        for (auto* child : { static_cast<juce::Component*> (&title), static_cast<juce::Component*> (&modelLabel),
                             static_cast<juce::Component*> (&factorLabel), static_cast<juce::Component*> (&note),
                             static_cast<juce::Component*> (&bypass), static_cast<juce::Component*> (&model),
                             static_cast<juce::Component*> (&factor) })
            addAndMakeVisible (child);

        bypassAttachment = std::make_unique<State::ButtonAttachment> (state, pid::saturationBypass, bypass);
        modelAttachment = std::make_unique<State::ComboBoxAttachment> (state, pid::saturationModel, model);
        factorAttachment = std::make_unique<State::ComboBoxAttachment> (state, pid::saturationFactor, factor);
        for (std::size_t i = 0; i < count; ++i)
        {
            auto& k = knobs[i];
            k.setComponentID (ids[i]); k.setName (names[i]); k.setTooltip (tips[i]);
            k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 78, 20);
            k.setRotaryParameters (juce::degreesToRadians (225.0f), juce::degreesToRadians (495.0f), true);
            setupLabel (labels[i], names[i]);
            labels[i].setJustificationType (juce::Justification::centred);
            addAndMakeVisible (labels[i]); addAndMakeVisible (k);
            knobAttachments[i] = std::make_unique<State::SliderAttachment> (state, ids[i], k);
            if (const auto* p = state.getParameter (ids[i]))
                k.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
        }
        refreshNow();
    }

    void SaturationPanel::resized()
    {
        auto area = getLocalBounds().reduced (12);
        auto top = area.removeFromTop (30);
        bypass.setBounds (top.removeFromRight (100).reduced (1));
        title.setBounds (top);
        area.removeFromTop (6);
        auto selectors = area.removeFromTop (48);
        auto first = selectors.removeFromLeft (selectors.getWidth()/2).reduced (4, 0);
        auto second = selectors.reduced (4, 0);
        modelLabel.setBounds (first.removeFromTop (18)); model.setBounds (first);
        factorLabel.setBounds (second.removeFromTop (18)); factor.setBounds (second);
        area.removeFromTop (8);
        note.setBounds (area.removeFromBottom (22));
        auto controls = area.removeFromBottom (juce::jlimit (110, 150, area.getHeight()/3));
        for (std::size_t i = 0; i < count; ++i)
        {
            auto cell = controls.removeFromLeft (controls.getWidth()/static_cast<int> (count-i)).reduced (2, 0);
            labels[i].setBounds (cell.removeFromTop (20));
            knobs[i].setBounds (cell);
        }
        plotArea = area.reduced (3, 5);
    }

    double SaturationPanel::preview (double x) const noexcept
    {
        const double wet = synthcat::dsp::controlledWet (x, previewModel, frame);
        return synthcat::dsp::controlledMix (x, wet, frame);
    }

    void SaturationPanel::refreshNow()
    {
        const auto read = [this](const char* id, float fallback)
        {
            const auto* p = state.getRawParameterValue (id);
            const float x = p == nullptr ? fallback : p->load (std::memory_order_relaxed);
            return std::isfinite (x) ? x : fallback;
        };
        std::array<float, 8> values { read (pid::saturationDrive, 0), read (pid::saturationMix, 100),
            read (pid::saturationCharacter, 0), read (pid::saturationIntensity, 100), read (pid::saturationOutput, 0),
            read (pid::saturationModel, 0), read (pid::saturationBypass, 1), read (pid::globalBypass, 0) };
        const auto active = activeFactor.load (std::memory_order_acquire);
        const auto requested = factor.getSelectedId() == 3 ? 8u : factor.getSelectedId() == 2 ? 4u : 2u;
        juce::String status = "OS / ";
        if (active == 0) status += "NOT PREPARED";
        else
        {
            status += "ACTIVE " + juce::String (static_cast<int> (active)) + "x";
            if (active != requested) status += " / NEXT " + juce::String (static_cast<int> (requested)) + "x";
        }
        factorLabel.setText (status, juce::dontSendNotification);
        if (hasPreview && values == last) return;
        last = values; hasPreview = true;
        synthcat::dsp::SaturationControls controls;
        controls.prepare (48000, { values[0], values[1]/100., values[2]/100., values[3]/100., values[4] });
        frame = controls.advance();
        previewModel = static_cast<synthcat::dsp::SaturationModel> (static_cast<unsigned> (juce::jlimit (0.0f, 3.0f, values[5])+.5f));
        // A coherent reference sine (peak 0.5). No live samples or audio-thread work.
        constexpr int n = 256;
        std::array<double, 9> re {}, im {};
        for (int i = 0; i < n; ++i)
        {
            const double p = 2*pi*i/n, y = preview (.5*std::sin (p));
            for (std::size_t h = 0; h < re.size(); ++h)
            {
                const double angle = p*static_cast<double> (h+1);
                re[h] += y*std::cos (angle); im[h] -= y*std::sin (angle);
            }
        }
        const double fundamental = std::hypot (re[0], im[0]);
        for (std::size_t h = 0; h < harmonics.size(); ++h)
            harmonics[h] = fundamental > 1e-12 ? juce::jlimit (-100.0, 0.0,
                20*std::log10 (std::max (1e-5, std::hypot (re[h], im[h])/fundamental))) : -100.0;
        repaint();
    }

    void SaturationPanel::paint (juce::Graphics& g)
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (t::panel); g.fillRoundedRectangle (bounds, 8);
        g.setColour (t::panelEdge); g.drawRoundedRectangle (bounds.reduced (.5f), 8, 1);
        drawPreview (g);
    }

    void SaturationPanel::drawPreview (juce::Graphics& g)
    {
        if (plotArea.getWidth() < 160 || plotArea.getHeight() < 65) return;
        auto area = plotArea;
        auto caption = area.removeFromTop (23);
        g.setColour (t::textDim);
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        const bool bypassed = last[6] >= .5f || last[7] >= .5f;
        g.drawFittedText (bypassed ? "TARGET PREVIEW / BYPASSED" : "TARGET PREVIEW / SATURATION ON", caption,
                          juce::Justification::centredLeft, 1);
        auto left = area.removeFromLeft (area.getWidth()/2).reduced (4);
        auto right = area.reduced (4);
        g.drawFittedText ("TRANSFER  +/-1 input", left.removeFromTop (18), juce::Justification::centredLeft, 1);
        g.drawFittedText ("HARMONICS (dBc, ref sine)", right.removeFromTop (18), juce::Justification::centredLeft, 1);
        auto l = left.toFloat().reduced (5, 6);
        auto r = right.toFloat().reduced (5, 6);
        if (l.getHeight() < 10 || r.getHeight() < 10) return;
        g.setColour (t::background); g.fillRoundedRectangle (l, 4); g.fillRoundedRectangle (r, 4);
        // Include both endpoints of the monotonic static transfer, avoiding Tube clipping in the plot.
        const double scale = std::max ({1.0, std::abs (preview (-1)), std::abs (preview (1))});
        const auto xcoord = [&](double x){return l.getCentreX()+static_cast<float> (x*l.getWidth()/2);};
        const auto ycoord = [&](double y){return l.getCentreY()-static_cast<float> (y/scale*l.getHeight()/2);};
        g.setColour (t::panelEdge); g.drawHorizontalLine (juce::roundToInt (l.getCentreY()), l.getX(), l.getRight());
        g.drawVerticalLine (juce::roundToInt (l.getCentreX()), l.getY(), l.getBottom());
        g.setColour (t::textDim); g.drawLine (xcoord(-1), ycoord(-1), xcoord(1), ycoord(1), 1);
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (l.toNearestInt());
            juce::Path line;
            for (int i = 0; i <= 192; ++i)
            {
                const double x = -1+2.*i/192;
                if (i == 0) line.startNewSubPath (xcoord(x), ycoord(preview(x)));
                else line.lineTo (xcoord(x), ycoord(preview(x)));
            }
            g.setColour (t::cyan); g.strokePath (line, juce::PathStrokeType (2));
        }
        // Explicit dBc ticks. H1 is the reference, not a measured input level.
        auto bars = r.withTrimmedLeft (29).withTrimmedTop (5).withTrimmedBottom (16);
        const float barWidth = bars.getWidth()/9;
        for (int db : {0, -50, -100})
        {
            const float y = bars.getY() - static_cast<float> (db)*bars.getHeight()/100;
            g.setColour (t::panelEdge);
            g.drawHorizontalLine (juce::roundToInt (y), bars.getX(), bars.getRight());
            g.setColour (t::textDim);
            g.drawFittedText (juce::String (db), juce::Rectangle<float> (r.getX(), y-6, 27, 12).toNearestInt(),
                              juce::Justification::centredRight, 1);
        }
        for (std::size_t i = 0; i < harmonics.size(); ++i)
        {
            const float x = bars.getX()+barWidth*static_cast<float> (i);
            const float h = bars.getHeight()*static_cast<float> ((100+harmonics[i])/100);
            g.setColour (i == 0 ? t::textDim : t::cyan);
            g.fillRect (x+2, bars.getBottom()-h, juce::jmax (1.0f, barWidth-4), h);
            g.setColour (t::textDim);
            g.drawText (juce::String (static_cast<int> (i+1)), juce::Rectangle<float> (x, bars.getBottom(), barWidth, 16).toNearestInt(), juce::Justification::centred);
        }
    }
}
