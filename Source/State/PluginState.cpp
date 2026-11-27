#include "PluginState.h"

namespace synthcat::state
{
    namespace
    {
        const juce::Identifier kVersionProp ("stateVersion");
        const juce::Identifier kChainNode   ("CHAIN");
        const juce::Identifier kOrderProp   ("order");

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

    std::unique_ptr<juce::XmlElement> serialise (const juce::ValueTree& parameterState, const juce::StringArray& chainOrder)
    {
        auto tree = parameterState.createCopy();
        tree.setProperty (kVersionProp, kCurrentVersion, nullptr);

        for (auto old = tree.getChildWithName (kChainNode); old.isValid(); old = tree.getChildWithName (kChainNode))
            tree.removeChild (old, nullptr);

        juce::ValueTree chain (kChainNode);
        chain.setProperty (kOrderProp, joinOrder (chainOrder), nullptr);
        tree.appendChild (chain, nullptr);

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
            tree.removeChild (chain, nullptr);
        }

        if (! p.fromNewerVersion)
            for (int v = p.version; v < kCurrentVersion; ++v)
                migrate (tree, v);

        p.parameters = tree;
        return p;
    }
}
