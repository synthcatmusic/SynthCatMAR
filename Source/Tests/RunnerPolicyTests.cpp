#include "RunnerPolicy.h"
#include "SynthCatTest.h"

class RunnerPolicyTests final : public synthcat::test::SynthCatTest
{
public:
    RunnerPolicyTests() : SynthCatTest ("Phase 2: test runner policy") {}

    void runTest() override
    {
        using namespace synthcat::test;
        const auto verdict = [] (std::vector<Outcome> o, std::vector<SkipRecord> s = {}, bool failOnSkip = false)
        {
            return evaluate (o, s, failOnSkip);
        };

        begin ("A run with no tests fails (exit 2)");
        {
            const auto v = verdict ({});
            expect (! v.passed);
            expectEquals (v.exitCode, 2);
            expect (v.problems.size() > 0);
        }

        begin ("A run in which no assertion executed fails (exit 2)");
        {
            const auto v = verdict ({ { "T", "a", 0, 0 }, { "T", "b", 0, 0 } });
            expect (! v.passed);
            expectEquals (v.exitCode, 2);
        }

        begin ("A normal passing run succeeds and counts correctly");
        {
            const auto v = verdict ({ { "T", "a", 3, 0 }, { "T", "b", 2, 0 } });
            expect (v.passed);
            expectEquals (v.exitCode, 0);
            expectEquals (v.checksPassed, 5);
            expectEquals (v.testsRun, 2);
            expectEquals (v.skipped, 0);
        }

        begin ("A sub-test that ran zero assertions and was not skipped fails (exit 2)");
        {
            const auto v = verdict ({ { "T", "a", 3, 0 }, { "T", "silent", 0, 0 } });
            expect (! v.passed);
            expectEquals (v.exitCode, 2);
        }

        begin ("An explicitly skipped sub-test is reported and does not fail the run");
        {
            const auto v = verdict ({ { "T", "a", 3, 0 }, { "T", "needs-linux", 0, 0 } },
                                    { { "T", "needs-linux", "not available" } });
            expect (v.passed);
            expectEquals (v.exitCode, 0);
            expectEquals (v.skipped, 1);
        }

        begin ("--fail-on-skip turns a skip into a failure (exit 3)");
        {
            const auto v = verdict ({ { "T", "a", 3, 0 }, { "T", "s", 0, 0 } }, { { "T", "s", "r" } }, true);
            expect (! v.passed);
            expectEquals (v.exitCode, 3);
        }

        begin ("Strict CI can allow only the absent official EBU fixture");
        {
            const std::vector<Outcome> results { { "T", "a", 3, 0 }, { "T", "ebu", 0, 0 }, { "T", "b", 0, 0 } };
            const SkipRecord ebu { "T", "ebu", "fixture unavailable", SkipKind::MissingOfficialEbuFiles };
            auto v = evaluate ({ results[0], results[1] }, { ebu }, true, true);
            expect (v.passed);
            expectEquals (v.skipped, 1);
            v = evaluate ({ results[0], results[1] }, { ebu }, true);
            expectEquals (v.exitCode, 3);
            v = evaluate (results, { ebu, { "T", "b", "another prerequisite" } }, true, true);
            expectEquals (v.exitCode, 3);
        }

        begin ("Failed checks fail the run (exit 1)");
        {
            const auto v = verdict ({ { "T", "a", 3, 1 } });
            expect (! v.passed);
            expectEquals (v.exitCode, 1);
            expectEquals (v.checksFailed, 1);
        }

        begin ("A policy violation takes precedence over plain failures (exit 2)");
        {
            const auto v = verdict ({ { "T", "a", 3, 1 }, { "T", "silent", 0, 0 } });
            expectEquals (v.exitCode, 2);
        }
    }
};

static RunnerPolicyTests runnerPolicyTests;
