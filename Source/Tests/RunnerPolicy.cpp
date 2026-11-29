#include "RunnerPolicy.h"

#include <algorithm>

namespace synthcat::test
{
    Verdict evaluate (const std::vector<Outcome>& outcomes, const std::vector<SkipRecord>& skips,
                      bool failOnSkip, bool allowMissingEbu)
    {
        Verdict v;
        v.testsRun = (int) outcomes.size();

        bool policyViolation = false;

        if (outcomes.empty())
        {
            v.problems.add ("No tests were executed (wrong category, or no tests registered).");
            policyViolation = true;
        }

        const auto isSkipped = [&] (const Outcome& o)
        {
            for (auto& s : skips)
                if (s.test == o.test && s.subtest == o.subtest)
                    return true;
            return false;
        };

        for (auto& o : outcomes)
        {
            v.checksPassed += o.passes;
            v.checksFailed += o.failures;

            if (o.passes + o.failures == 0 && ! isSkipped (o))
            {
                v.problems.add ("'" + o.test + " / " + o.subtest + "' executed no assertions and was not marked as skipped.");
                policyViolation = true;
            }
        }

        v.skipped = (int) skips.size();
        const auto unexpectedSkips = (int) std::count_if (skips.begin(), skips.end(), [allowMissingEbu] (const auto& skip)
        {
            return ! allowMissingEbu || skip.kind != SkipKind::MissingOfficialEbuFiles;
        });

        if (! outcomes.empty() && v.checksPassed + v.checksFailed == 0)
        {
            v.problems.add ("No assertions were executed in the whole run.");
            policyViolation = true;
        }

        if (v.checksFailed > 0)
            v.problems.add (juce::String (v.checksFailed) + " check(s) failed.");

        if (failOnSkip && unexpectedSkips > 0)
            v.problems.add (juce::String (unexpectedSkips) + " unexpected skip(s) with --fail-on-skip.");

        if (policyViolation)                       v.exitCode = 2;
        else if (v.checksFailed > 0)               v.exitCode = 1;
        else if (failOnSkip && unexpectedSkips > 0)      v.exitCode = 3;
        else                                       v.exitCode = 0;

        v.passed = v.exitCode == 0;
        return v;
    }
}
