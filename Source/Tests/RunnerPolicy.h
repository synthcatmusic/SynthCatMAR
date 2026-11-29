#pragma once

#include <vector>
#include <juce_core/juce_core.h>

namespace synthcat::test
{
    struct Outcome    { juce::String test, subtest; int passes = 0, failures = 0; };
    enum class SkipKind { Other, MissingOfficialEbuFiles };
    struct SkipRecord
    {
        juce::String test, subtest, reason;
        SkipKind kind = SkipKind::Other;
    };

    struct Verdict
    {
        bool passed   = false;
        int  exitCode = 2;
        int  testsRun = 0, checksPassed = 0, checksFailed = 0, skipped = 0;
        juce::StringArray problems;
    };

    /** Decides whether a test run counts as success.

        Exit codes:  0 success
                     1 at least one failed check
                     2 policy violation: no tests ran, no assertions ran, or a (sub)test that was not
                       explicitly skipped executed zero assertions
                     3 tests were skipped and failOnSkip was requested
        When several apply the first of 2, 1, 3 wins. */
    Verdict evaluate (const std::vector<Outcome>& outcomes,
                      const std::vector<SkipRecord>& skips,
                      bool failOnSkip, bool allowMissingEbu = false);
}
