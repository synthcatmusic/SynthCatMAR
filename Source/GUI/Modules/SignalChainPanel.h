#pragma once

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include "DSP/Chain/ModuleChain.h"
#include "GUI/Theme/Colours.h"

namespace synthcat::gui
{
    /** Message-thread view of the existing routing mailbox. No DSP or APVTS changes. */
    class SignalChainPanel final : public juce::Component
    {
    public:
        explicit SignalChainPanel (dsp::ModuleChain& c) : chain (c)
        {
            setComponentID ("signal_chain_panel");
            title.setText ("SIGNAL CHAIN", juce::dontSendNotification);
            title.setFont (juce::Font (juce::FontOptions (18.0f).withStyle ("Bold")));
            title.setColour (juce::Label::textColourId, theme::cyan);
            status.setComponentID ("chain_status");
            status.setFont (juce::Font (juce::FontOptions (12.0f)));
            hint.setText ("Top to bottom = signal flow. Fixed stages cannot move.", juce::dontSendNotification);
            hint.setColour (juce::Label::textColourId, theme::textDim);
            hint.setFont (juce::Font (juce::FontOptions (12.0f)));
            reset.setComponentID ("chain_reset");
            reset.setTooltip ("Restore the registration order, preserving all parameter values.");
            reset.onClick = [this]
            {
                chain.requestOrder (chain.sanitiseOrder (juce::StringArray()));
                refreshNow();
            };
            for (auto* component : { static_cast<juce::Component*> (&title), static_cast<juce::Component*> (&status),
                                     static_cast<juce::Component*> (&hint), static_cast<juce::Component*> (&reset) })
                addAndMakeVisible (component);
            for (int i = 0; i < dsp::ModuleChain::kMaxModules; ++i)
            {
                auto& row = rows[static_cast<std::size_t> (i)];
                row.name.setComponentID ("chain_name_" + juce::String (i));
                row.up.setComponentID ("chain_up_" + juce::String (i));
                row.down.setComponentID ("chain_down_" + juce::String (i));
                row.name.setFont (juce::Font (juce::FontOptions (14.0f)));
                row.up.setTooltip ("Move this module earlier in the signal chain.");
                row.down.setTooltip ("Move this module later in the signal chain.");
                row.up.onClick = [this, i] { move (i, -1); };
                row.down.onClick = [this, i] { move (i, 1); };
                addChildComponent (row.name);
                addChildComponent (row.up);
                addChildComponent (row.down);
            }
            refreshNow();
        }

        void refreshNow()
        {
            const auto next = chain.getRequestedOrder();
            const auto active = chain.getActiveOrder();
            const bool transitioning = chain.isTransitioning();
            if (next != displayed)
            {
                displayed = next;
                for (int i = 0; i < dsp::ModuleChain::kMaxModules; ++i)
                {
                    auto& row = rows[static_cast<std::size_t> (i)];
                    const bool present = i < displayed.size();
                    row.name.setVisible (present);
                    if (!present)
                    {
                        row.up.setVisible (false);
                        row.down.setVisible (false);
                        continue;
                    }
                    const auto info = chain.getModuleInfo (chain.findModule (displayed[i]));
                    const bool movable = info.anchor == dsp::Anchor::None;
                    const auto name = info.id == "output_gain" ? juce::String ("Pre-limiter Gain") : info.displayName;
                    row.name.setText (juce::String (i + 1) + ".  " + name + (movable ? "" : "  [FIXED]"), juce::dontSendNotification);
                    row.name.setColour (juce::Label::textColourId, movable ? theme::text : theme::textDim);
                    row.up.setVisible (movable);
                    row.down.setVisible (movable);
                    row.up.setEnabled (canMove (displayed, i, -1));
                    row.down.setEnabled (canMove (displayed, i, 1));
                    row.up.setTitle ("Move " + name + " up");
                    row.down.setTitle ("Move " + name + " down");
                }
                reset.setEnabled (displayed != chain.sanitiseOrder (juce::StringArray()));
                resized();
                repaint();
            }
            // Mailboxes are sampled independently; never claim settled while a change is pending.
            const auto text = transitioning ? "TRANSITIONING - aligned dry path"
                              : next != active ? "PENDING - applies when audio is processed"
                                               : "ORDER APPLIED";
            status.setColour (juce::Label::textColourId, transitioning || next != active ? theme::warning : theme::cyan);
            status.setText (text, juce::dontSendNotification);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (14);
            auto header = area.removeFromTop (32);
            reset.setBounds (header.removeFromRight (100).reduced (0, 3));
            title.setBounds (header);
            status.setBounds (area.removeFromTop (24));
            hint.setBounds (area.removeFromBottom (24));
            area.removeFromTop (6);
            const int count = juce::jmax (1, displayed.size());
            const int height = juce::jmax (1, juce::jmin (48, area.getHeight() / count));
            for (int i = 0; i < displayed.size(); ++i)
            {
                auto& row = rows[static_cast<std::size_t> (i)];
                auto line = area.removeFromTop (height).reduced (4, 3);
                row.down.setBounds (line.removeFromRight (64));
                line.removeFromRight (6);
                row.up.setBounds (line.removeFromRight (64));
                line.removeFromRight (8);
                row.name.setBounds (line);
            }
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (theme::panel);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 8.0f);
            g.setColour (theme::panelEdge);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);
            for (int i = 0; i < displayed.size(); ++i)
            {
                const auto& row = rows[static_cast<std::size_t> (i)];
                auto bounds = row.name.getBounds().getUnion (row.down.getBounds()).expanded (3, 1);
                g.setColour (theme::track);
                g.fillRoundedRectangle (bounds.toFloat(), 4.0f);
            }
        }

    private:
        struct Row { juce::Label name; juce::TextButton up { "UP" }, down { "DOWN" }; };
        dsp::ModuleChain& chain;
        std::array<Row, dsp::ModuleChain::kMaxModules> rows;
        juce::Label title, status, hint;
        juce::TextButton reset { "RESET ORDER" };
        juce::StringArray displayed;

        bool canMove (const juce::StringArray& order, int index, int delta) const
        {
            const int target = index + delta;
            if (!juce::isPositiveAndBelow (index, order.size()) || !juce::isPositiveAndBelow (target, order.size()))
                return false;
            return chain.getModuleInfo (chain.findModule (order[index])).anchor == dsp::Anchor::None
                && chain.getModuleInfo (chain.findModule (order[target])).anchor == dsp::Anchor::None;
        }

        void move (int index, int delta)
        {
            auto current = chain.getRequestedOrder();
            // A host state restore may have changed the order since this row was painted.
            // Ignore the stale click instead of moving a different module.
            if (current == displayed && canMove (current, index, delta))
            {
                const auto moved = current[index];
                current.set (index, current[index + delta]);
                current.set (index + delta, moved);
                chain.requestOrder (current);
            }
            refreshNow();
        }
    };
}
