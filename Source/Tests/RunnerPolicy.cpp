#include "RunnerPolicy.h"

namespace synthcat::test
{
    Verdict evaluate (const std::vector<Outcome>& outcomes, const std::vector<SkipRecord>& skips, bool failOnSkip)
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

        if (! outcomes.empty() && v.checksPassed + v.checksFailed == 0)
        {
            v.problems.add ("No assertions were executed in the whole run.");
            policyViolation = true;
        }

        if (v.checksFailed > 0)
            v.problems.add (juce::String (v.checksFailed) + " check(s) failed.");

        if (failOnSkip && v.skipped > 0)
            v.problems.add (juce::String (v.skipped) + " test(s) were skipped and --fail-on-skip is set.");

        if (policyViolation)                       v.exitCode = 2;
        else if (v.checksFailed > 0)               v.exitCode = 1;
        else if (failOnSkip && v.skipped > 0)      v.exitCode = 3;
        else                                       v.exitCode = 0;

        v.passed = v.exitCode == 0;
        return v;
    }
}
