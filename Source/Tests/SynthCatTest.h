#pragma once

#include <vector>
#include <juce_core/juce_core.h>
#include "RunnerPolicy.h"

namespace synthcat::test
{
    /** Registry of tests that chose not to run (read by the runner and reported at the end). */
    inline std::vector<SkipRecord>& skipRegistry()
    {
        static std::vector<SkipRecord> records;
        return records;
    }

    /** Base class for all SynthCat tests.
        Use begin() instead of beginTest(), and skip() when a test cannot run on this platform:
        a silent early return would look like a pass. */
    class SynthCatTest : public juce::UnitTest
    {
    public:
        explicit SynthCatTest (const juce::String& testName) : juce::UnitTest (testName, "SynthCat") {}

    protected:
        void begin (const juce::String& subtest)
        {
            currentSubtest = subtest;
            beginTest (subtest);
        }

        void skip (const juce::String& reason, SkipKind kind = SkipKind::Other)
        {
            skipRegistry().push_back ({ getName(), currentSubtest, reason, kind });
            logMessage ("  SKIPPED: " + reason);
        }

    private:
        juce::String currentSubtest;
    };
}
