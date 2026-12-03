#include "PluginState.h"

namespace synthcat::state
{
    namespace
    {
        const juce::Identifier kVersionProp ("stateVersion");
        const juce::Identifier kChainNode   ("CHAIN");
        const juce::Identifier kOrderProp   ("order");
        const juce::Identifier kAnalysisNode ("ANALYSIS");

        int readInt (const juce::ValueTree& tree, const char* key, int fallback)
        {
            const auto s = tree.getProperty (juce::Identifier (key)).toString();
            if (s.isEmpty() || s.length() > 8 || !s.containsOnly ("0123456789")) return fallback;
            return s.getIntValue();
        }

        bool readBool (const juce::ValueTree& tree, const char* key, bool fallback)
        {
            const auto v = readInt (tree, key, fallback ? 1 : 0);
            return v == 0 ? false : v == 1 ? true : fallback;
        }

        /** Upgrades `tree` from `fromVersion` to the current layout, one step at a time.
            v1 -> v2: nothing to rewrite; the CHAIN node is simply absent and defaults apply. */
        void migrate (juce::ValueTree& /*tree*/, int /*fromVersion*/) {}
    }

    juce::String joinOrder (const juce::StringArray& order) { return order.joinIntoString (","); }

    juce::StringArray splitOrder (const juce::String& text)
    {
        juce::StringArray out;
        out.addTokens (text, ",", "");
        out.trim();
        out.removeEmptyStrings();
        return out;
    }

    std::unique_ptr<juce::XmlElement> serialise (const juce::ValueTree& parameterState, const juce::StringArray& chainOrder, const AnalysisSettings& analysis)
    {
        auto tree = parameterState.createCopy();
        tree.setProperty (kVersionProp, kCurrentVersion, nullptr);

        for (auto old = tree.getChildWithName (kChainNode); old.isValid(); old = tree.getChildWithName (kChainNode))
            tree.removeChild (old, nullptr);

        juce::ValueTree chain (kChainNode);
        chain.setProperty (kOrderProp, joinOrder (chainOrder), nullptr);
        tree.appendChild (chain, nullptr);

        for (auto old = tree.getChildWithName (kAnalysisNode); old.isValid(); old = tree.getChildWithName (kAnalysisNode))
            tree.removeChild (old, nullptr);
        const auto a = analysis.sanitised();
        juce::ValueTree node (kAnalysisNode);
        node.setProperty ("fftSize", a.fftSize, nullptr);
        node.setProperty ("window", a.window, nullptr);
        node.setProperty ("smooth", static_cast<int> (a.smooth), nullptr);
        node.setProperty ("analysisVisible", static_cast<int> (a.analysisVisible), nullptr);
        node.setProperty ("source", a.display.source, nullptr);
        node.setProperty ("octave", a.display.octave, nullptr);
        node.setProperty ("zoom", a.display.zoom, nullptr);
        node.setProperty ("hold", static_cast<int> (a.display.hold), nullptr);
        node.setProperty ("trails", static_cast<int> (a.display.trails), nullptr);
        node.setProperty ("scope", static_cast<int> (a.display.scope), nullptr);
        tree.appendChild (node, nullptr);
        return tree.createXml();
    }

    std::optional<Parsed> parse (const juce::XmlElement& xml, const juce::Identifier& expectedRootType)
    {
        if (! xml.hasTagName (expectedRootType.toString()))
            return std::nullopt;

        auto tree = juce::ValueTree::fromXml (xml);
        if (! tree.isValid())
            return std::nullopt;

        Parsed p;
        const int declared = (int) tree.getProperty (kVersionProp, 1);
        p.version          = declared >= 1 ? declared : 1;
        p.fromNewerVersion = p.version > kCurrentVersion;
        p.migrated         = p.version < kCurrentVersion;

        if (auto chain = tree.getChildWithName (kChainNode); chain.isValid())
        {
            p.hasChainOrder = chain.hasProperty (kOrderProp);
            p.chainOrder    = splitOrder (chain.getProperty (kOrderProp).toString());
            do { tree.removeChild (chain, nullptr); chain = tree.getChildWithName (kChainNode); }
            while (chain.isValid());
        }

        if (auto node = tree.getChildWithName (kAnalysisNode); node.isValid())
        {
            if (p.version >= 3)
            {
                auto& a = p.analysis;
                a.fftSize = readInt (node, "fftSize", a.fftSize);
                a.window = readInt (node, "window", a.window);
                a.smooth = readBool (node, "smooth", a.smooth);
                a.analysisVisible = readBool (node, "analysisVisible", a.analysisVisible);
                a.display.source = readInt (node, "source", a.display.source);
                a.display.octave = readInt (node, "octave", a.display.octave);
                a.display.zoom = readInt (node, "zoom", a.display.zoom);
                a.display.hold = readBool (node, "hold", a.display.hold);
                a.display.trails = readBool (node, "trails", a.display.trails);
                a.display.scope = readBool (node, "scope", a.display.scope);
                a = a.sanitised();
            }
            do { tree.removeChild (node, nullptr); node = tree.getChildWithName (kAnalysisNode); }
            while (node.isValid());
        }

        if (! p.fromNewerVersion)
            for (int v = p.version; v < kCurrentVersion; ++v)
                migrate (tree, v);

        p.parameters = tree;
        return p;
    }
}
