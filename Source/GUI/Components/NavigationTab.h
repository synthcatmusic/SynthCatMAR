#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <cstdlib>
#include <algorithm>
#include "GUI/Theme/Colours.h"

namespace synthcat::gui
{
    // Same dark palette as the existing editor. Only free processing tabs have a drag grip.
    class NavigationTab final : public juce::TextButton
    {
    public:
        NavigationTab (const juce::String& name, const juce::String& shortName,
                       bool canDrag = false, bool fixedEnd = false)
            : juce::TextButton (name), fullName (name), compactName (shortName),
              movable (canDrag), locked (fixedEnd)
        {
            setWantsKeyboardFocus (true);
            setTitle (fullName);
            if (movable)
                setTooltip (fullName + " - Click to open. Drag horizontally to reorder; Alt+Left/Right also moves this module.");
            else if (locked)
                setTooltip (fullName + " - Fixed at the end of the signal chain.");
            else
                setTooltip (fullName + " - Click to open.");
        }

        std::function<void()> onDragBegin;
        std::function<void(juce::Point<int>)> onDragMove, onDragEnd;
        std::function<void(int)> onKeyboardMove;
        bool isMovable() const noexcept { return movable; }
        bool isLocked() const noexcept { return locked; }
        const juce::String& getFullName() const noexcept { return fullName; }
        const juce::String& getCompactName() const noexcept { return compactName; }
        void setCompact (bool compact)
        {
            const auto& text = compact ? compactName : fullName;
            if (getButtonText() != text) setButtonText (text);
            // Keep the accessible title independent of the visible abbreviation.
            if (getTitle() != fullName) setTitle (fullName);
        }
        int requiredCellWidth (bool compact) const
        {
            const auto& text = compact ? compactName : fullName;
            const auto regular = juce::Font (juce::FontOptions (13.0f).withStyle ("Regular"));
            const auto bold = juce::Font (juce::FontOptions (13.0f).withStyle ("Bold"));
            const auto textWidth = std::max (juce::GlyphArrangement::getStringWidthInt (regular,text),
                                             juce::GlyphArrangement::getStringWidthInt (bold,text));
            // 18 px label inset, 11 px grip/lock, 2 px cell gutter, 4 px safety.
            return textWidth + 24 + ((movable || locked) ? 11 : 0);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragging = false;
            armed = movable && e.mods.isLeftButtonDown();
            juce::TextButton::mouseDown (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (armed && getParentComponent() != nullptr
                && (dragging || std::abs (e.getDistanceFromDragStartX()) >= 5))
            {
                if (!dragging)
                {
                    dragging = true;
                    if (onDragBegin) onDragBegin();
                }
                if (onDragMove) onDragMove (e.getEventRelativeTo (getParentComponent()).getPosition());
            }
            juce::TextButton::mouseDrag (e);
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            const bool wasDragging = dragging;
            dragging = armed = false;
            if (wasDragging && getParentComponent() != nullptr && onDragEnd)
                onDragEnd (e.getEventRelativeTo (getParentComponent()).getPosition());
            juce::TextButton::mouseUp (e);
        }
        bool keyPressed (const juce::KeyPress& key) override
        {
            if (movable && key.getModifiers().isAltDown() && onKeyboardMove)
            {
                if (key.getKeyCode() == juce::KeyPress::leftKey) { onKeyboardMove (-1); return true; }
                if (key.getKeyCode() == juce::KeyPress::rightKey) { onKeyboardMove (1); return true; }
            }
            return juce::TextButton::keyPressed (key);
        }

        void paintButton (juce::Graphics& g, bool hover, bool down) override
        {
            namespace t = theme;
            const auto b = getLocalBounds().toFloat().reduced (0.5f);
            juce::Path outline;
            outline.startNewSubPath (b.getX(), b.getBottom());
            outline.lineTo (b.getX()+5, b.getY()+5);
            outline.quadraticTo (b.getX()+6,b.getY(),b.getX()+13,b.getY());
            outline.lineTo (b.getRight()-13,b.getY());
            outline.quadraticTo (b.getRight()-6,b.getY(),b.getRight()-5,b.getY()+5);
            outline.lineTo (b.getRight(),b.getBottom());
            outline.closeSubPath();
            const bool selected = getToggleState();
            g.setColour (selected ? t::panel : (hover || down ? t::track.brighter (.12f) : t::track));
            g.fillPath (outline);
            g.setColour (selected ? t::cyan : t::panelEdge.brighter (.25f));
            g.strokePath (outline, juce::PathStrokeType (selected ? 1.5f : 1.0f));
            auto label = getLocalBounds().reduced (9,2);
            if (movable)
            {
                const auto grip = label.removeFromLeft (11);
                g.setColour (t::textDim);
                for (int x = 0; x < 2; ++x)
                    for (int y = 0; y < 3; ++y)
                        g.fillEllipse (static_cast<float> (grip.getX()+1+x*4),
                                       static_cast<float> (grip.getCentreY()-5+y*4),2.0f,2.0f);
            }
            if (locked)
            {
                auto lock = label.removeFromRight (11).toFloat();
                const auto x=lock.getCentreX(), y=lock.getCentreY();
                g.setColour (t::textDim);
                g.drawRoundedRectangle (x-2.5f,y-6,5,7,2,1.2f);
                g.fillRoundedRectangle (x-4,y-1,8,7,1);
            }
            g.setColour (selected ? t::text : t::textDim.brighter (.25f));
            g.setFont (juce::Font (juce::FontOptions (13.0f).withStyle (selected ? "Bold" : "Regular")));
            g.drawFittedText (getButtonText(), label, juce::Justification::centred, 1, .65f);
            if (hasKeyboardFocus (false))
            {
                g.setColour (t::cyan.withAlpha (.6f));
                g.drawRect (getLocalBounds().reduced (4), 1);
            }
        }
    private:
        const juce::String fullName, compactName;
        const bool movable, locked;
        bool armed = false, dragging = false;
    };
}
