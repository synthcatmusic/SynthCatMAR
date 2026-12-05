#include "SynthCatLookAndFeel.h"
#include "Colours.h"
#include <cmath>

namespace synthcat::gui
{
    namespace t = synthcat::theme;

    SynthCatLookAndFeel::SynthCatLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, t::background);
        setColour (juce::Label::textColourId, t::textDim);
        setColour (juce::Slider::textBoxTextColourId, t::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TooltipWindow::backgroundColourId, t::panel);
        setColour (juce::TooltipWindow::textColourId, t::text);
        setColour (juce::TooltipWindow::outlineColourId, t::panelEdge);
    }

    juce::Font SynthCatLookAndFeel::getLabelFont (juce::Label& label)
    {
        return juce::Font (juce::FontOptions (label.getFont().getHeight()));
    }

    void SynthCatLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                                float sliderPos, float startAngle, float endAngle,
                                                juce::Slider& slider)
    {
        const auto id=slider.getComponentID();
        if(id.startsWith("compressor_")&&slider.isColourSpecified(juce::Slider::rotarySliderFillColourId))
        {
            // Compressor-specific face: retain the existing slider, host gestures
            // and parameter scaling; only change the visual representation.
            const auto b=juce::Rectangle<float>(float(x),float(y),float(width),float(height)).reduced(2.f);
            const float radius=juce::jmin(44.f,juce::jmin(b.getWidth(),b.getHeight())*.5f);
            if(radius<6.f)return;
            const auto c=b.getCentre();
            const float stroke=juce::jlimit(2.f,4.f,radius*.14f), arc=radius-stroke*.5f;
            const float angle=startAngle+juce::jlimit(0.f,1.f,sliderPos)*(endAngle-startAngle);
            const auto accent=slider.findColour(juce::Slider::rotarySliderFillColourId);
            const float anchor=slider.getMinimum()<0.&&slider.getMaximum()>0.
                ?startAngle+float(slider.valueToProportionOfLength(0.))*(endAngle-startAngle):startAngle;
            juce::Path track;track.addCentredArc(c.x,c.y,arc,arc,0.f,startAngle,endAngle,true);
            g.setColour(t::track.brighter(.22f));g.strokePath(track,juce::PathStrokeType(stroke,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
            if(std::abs(angle-anchor)>1.e-5f){
                juce::Path value;value.addCentredArc(c.x,c.y,arc,arc,0.f,juce::jmin(anchor,angle),juce::jmax(anchor,angle),true);
                g.setColour(accent);g.strokePath(value,juce::PathStrokeType(stroke,juce::PathStrokeType::curved,juce::PathStrokeType::rounded));
            }
            const float face=juce::jmax(3.f,arc-stroke-2.f);
            const juce::Rectangle<float> body(c.x-face,c.y-face,face*2.f,face*2.f);
            g.setGradientFill(juce::ColourGradient(t::track.brighter(slider.isMouseOverOrDragging()?.35f:.16f),body.getTopLeft(),t::background,body.getBottomRight(),false));
            g.fillEllipse(body);g.setColour(t::panelEdge.brighter(.22f));g.drawEllipse(body,1.f);
            juce::Path mark;mark.addRoundedRectangle(-1.f,-face+2.f,2.f,juce::jmax(2.f,face*.43f),1.f);
            g.setColour(t::text);g.fillPath(mark,juce::AffineTransform::rotation(angle).translated(c.x,c.y));
            return;
        }
        const bool fineq=(id.startsWith("eq_edit_")||id=="eq_float_range")&&slider.isColourSpecified(juce::Slider::rotarySliderFillColourId);
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (fineq ? 3.0f : 6.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto centre  = bounds.getCentre();
        const float arcWidth = juce::jmax (3.0f, radius * 0.12f);
        const float arcRadius = radius - arcWidth * 0.5f;

        const float angle = startAngle + sliderPos * (endAngle - startAngle);

        // The value arc starts at the 0 position when the range straddles zero (bipolar dB knobs).
        float anchorPos = 0.0f;
        if (slider.getMinimum() < 0.0 && (slider.getMaximum() > 0.0 || (fineq && slider.getMaximum() == 0.0)))
            anchorPos = (float) slider.valueToProportionOfLength (0.0);
        const float anchorAngle = startAngle + anchorPos * (endAngle - startAngle);

        juce::Path track;
        track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, startAngle, endAngle, true);
        g.setColour (t::track);
        g.strokePath (track, juce::PathStrokeType (arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path value;
        value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f,
                             juce::jmin (anchorAngle, angle), juce::jmax (anchorAngle, angle), true);
        const auto accent=fineq?slider.findColour(juce::Slider::rotarySliderFillColourId):t::cyan;
        g.setGradientFill (juce::ColourGradient (fineq?accent.darker(.35f):t::electricBlue, bounds.getBottomLeft(),
                                                 accent, bounds.getTopRight(), false));
        g.strokePath (value, juce::PathStrokeType (arcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Knob body
        const float bodyRadius = arcRadius - arcWidth - 3.0f;
        g.setGradientFill (juce::ColourGradient (t::backgroundHi.brighter (0.15f), centre.x, centre.y - bodyRadius,
                                                 t::background, centre.x, centre.y + bodyRadius, false));
        g.fillEllipse (centre.x - bodyRadius, centre.y - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f);
        g.setColour (t::panelEdge);
        g.drawEllipse (centre.x - bodyRadius, centre.y - bodyRadius, bodyRadius * 2.0f, bodyRadius * 2.0f, 1.0f);

        // Pointer
        juce::Path pointer;
        pointer.addRoundedRectangle (-1.5f, -bodyRadius + 3.0f, 3.0f, bodyRadius * 0.62f, 1.5f);
        g.setColour (t::text);
        g.fillPath (pointer, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
    }

    void SynthCatLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                                bool highlighted, bool /*down*/)
    {
        const auto bounds = button.getLocalBounds().toFloat().reduced (1.0f);
        const bool on = button.getToggleState();

        if (on)
        {
            g.setColour (t::warning.withAlpha (highlighted ? 1.0f : 0.9f));
            g.fillRoundedRectangle (bounds, 5.0f);
        }
        else
        {
            g.setColour (highlighted ? t::panelEdge.brighter (0.2f) : t::panelEdge);
            g.drawRoundedRectangle (bounds, 5.0f, 1.2f);
        }

        g.setColour (on ? t::background : t::textDim);
        const float fontSize=button.getComponentID()=="compressor_auto_release"?9.f:juce::jmin(13.0f,bounds.getHeight()*.5f);
        g.setFont (juce::Font (juce::FontOptions (fontSize).withStyle ("Bold")));
        g.drawText (button.getButtonText(), bounds, juce::Justification::centred);
    }
}
