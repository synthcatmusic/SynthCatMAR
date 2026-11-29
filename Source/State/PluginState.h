#pragma once

#include <memory>
#include <optional>
#include "AnalysisPreferences.h"
#include <juce_data_structures/juce_data_structures.h>
#include <juce_core/juce_core.h>

/** Versioned plugin state serialisation.

    Format history
      v1  (plugin 0.1.0)  <SYNTHCAT_STATE stateVersion="1"> <PARAM id=... value=.../> ... </SYNTHCAT_STATE>
      v2  (plugin 0.2.0)  same, plus <CHAIN order="id,id,..."/> holding the module processing order.
      v3  (Phase 4) adds ANALYSIS preferences; absent fields default, audition never saved.

    Rules
      * Older versions always load (missing data takes defaults) - migrations live in migrate().
      * Newer versions load best-effort: unknown parameters / children / ids are ignored.
      * Parameter IDs and module IDs are never renamed or reused. */
namespace synthcat::state
{
    inline constexpr int kCurrentVersion = 3;

    struct Parsed
    {
        juce::ValueTree   parameters;            // APVTS state tree (CHAIN child removed)
        int               version = 1;           // version found in the data
        bool              fromNewerVersion = false;
        bool              migrated = false;      // true if version < kCurrentVersion
        bool              hasChainOrder = false;
        juce::StringArray chainOrder;
        AnalysisSettings analysis;
    };

    std::unique_ptr<juce::XmlElement> serialise (const juce::ValueTree& parameterState,
                                                 const juce::StringArray& chainOrder,
                                                 const AnalysisSettings& analysis = {});

    /** Returns nullopt if the XML is not a SynthCat state tree (wrong root, garbage). */
    std::optional<Parsed> parse (const juce::XmlElement& xml, const juce::Identifier& expectedRootType);

    juce::String joinOrder (const juce::StringArray& order);
    juce::StringArray splitOrder (const juce::String& text);
}
