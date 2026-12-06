#include <iostream>
#include <string>
#include <vector>

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

#include "AllocationTracker.h"
#include "RunnerPolicy.h"
#include "SynthCatTest.h"

int runPluginBenchmark(bool transientOnly=false, bool reverse=false, bool multibandOnly=false, bool phaseAudit=false);

int runMultibandRenderBenchmark(bool reverse);
int runInstanceBenchmark(bool reverse);

namespace
{
    struct ConsoleRunner final : juce::UnitTestRunner
    {
        void logMessage (const juce::String& message) override { std::cout << message << std::endl; }
    };
}

/** Usage: SynthCatTests [category] [--fail-on-skip [--allow-missing-ebu]]
    Runs only the project's own tests (category "SynthCat") unless another category is named.
    Exit codes: 0 ok | 1 failed checks | 2 no tests / no assertions / silent test | 3 skips with --fail-on-skip. */
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    if (argc == 2 && std::string(argv[1]) == "--benchmark-instances")
        return runInstanceBenchmark(false);
    if (argc == 2 && std::string(argv[1]) == "--benchmark-instances-reverse")
        return runInstanceBenchmark(true);

    if (argc == 2 && std::string(argv[1]) == "--benchmark-plugin")
        return runPluginBenchmark();
    if (argc == 2 && std::string(argv[1]) == "--benchmark-transient")
        return runPluginBenchmark(true);
    if (argc == 2 && std::string(argv[1]) == "--benchmark-transient-reverse")
        return runPluginBenchmark(true,true);

    if (argc == 2 && std::string(argv[1]) == "--benchmark-multiband")
        return runPluginBenchmark(false,false,true);
    if (argc == 2 && std::string(argv[1]) == "--benchmark-multiband-reverse")
        return runPluginBenchmark(false,true,true);

    if (argc == 2 && std::string(argv[1]) == "--benchmark-phase-audit")
        return runPluginBenchmark(false,false,false,true);
    if (argc == 2 && std::string(argv[1]) == "--benchmark-phase-audit-reverse")
        return runPluginBenchmark(false,true,false,true);

    if (argc == 2 && std::string(argv[1]) == "--benchmark-multiband-render")
        return runMultibandRenderBenchmark(false);
    if (argc == 2 && std::string(argv[1]) == "--benchmark-multiband-render-reverse")
        return runMultibandRenderBenchmark(true);

    juce::String category = "SynthCat";
    bool failOnSkip = false;
    bool allowMissingEbu = false;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg (argv[i]);
        if (arg == "--fail-on-skip")
            failOnSkip = true;
        else if (arg == "--allow-missing-ebu")
            allowMissingEbu = true;
        else if (arg.startsWith ("--"))
        {
            std::cerr << "Unknown option: " << arg << std::endl;
            return 2;
        }
        else
            category = arg;
    }

    if (allowMissingEbu && ! failOnSkip)
    {
        std::cerr << "--allow-missing-ebu requires --fail-on-skip" << std::endl;
        return 2;
    }

    std::cout << "Allocation tracking: " << synthcat::test::allocationCoverageDescription() << std::endl;

    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory (category);

    std::vector<synthcat::test::Outcome> outcomes;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        const auto* r = runner.getResult (i);
        outcomes.push_back ({ r->unitTestName, r->subcategoryName, r->passes, r->failures });
    }

    const auto& skips = synthcat::test::skipRegistry();
    const auto verdict = synthcat::test::evaluate (outcomes, skips, failOnSkip, allowMissingEbu);

    std::cout << "\n==== Summary (category: " << category << ") ====" << std::endl;
    for (auto& o : outcomes)
    {
        bool wasSkipped = false;
        for (auto& s : skips)
            wasSkipped = wasSkipped || (s.test == o.test && s.subtest == o.subtest);

        const char* tag = o.failures > 0                         ? "[FAIL] "
                        : (o.passes == 0 && wasSkipped)          ? "[SKIP] "
                        : (o.passes == 0)                        ? "[NONE] "
                                                                 : "[ OK ] ";
        std::cout << tag << o.test << " / " << o.subtest
                  << "  (" << o.passes << " passed, " << o.failures << " failed)" << std::endl;
    }

    if (! skips.empty())
    {
        std::cout << "\nSkipped tests (NOT run):" << std::endl;
        for (auto& s : skips)
            std::cout << "  - " << s.test << " / " << s.subtest << ": " << s.reason << std::endl;
    }

    for (auto& p : verdict.problems)
        std::cout << "PROBLEM: " << p << std::endl;

    std::cout << "\nTests: " << verdict.testsRun << "   Checks passed: " << verdict.checksPassed
              << "   failed: " << verdict.checksFailed << "   Skipped: " << verdict.skipped << std::endl;
    std::cout << (verdict.passed ? "RESULT: PASS" : "RESULT: FAIL") << " (exit code " << verdict.exitCode << ")" << std::endl;
    return verdict.exitCode;
}
