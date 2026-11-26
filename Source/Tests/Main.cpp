#include <iostream>
#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>

namespace
{
    struct ConsoleRunner final : juce::UnitTestRunner
    {
        void logMessage (const juce::String& message) override { std::cout << message << std::endl; }
    };
}

// Runs only the project's own tests (category "SynthCat"), not JUCE's built-in self-tests.
// Pass a different category name as argv[1] to run something else (e.g. "JUCE" internals).
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::String category = argc > 1 ? juce::String (argv[1]) : juce::String ("SynthCat");

    ConsoleRunner runner;
    runner.setAssertOnFailure (false);
    runner.runTestsInCategory (category);

    int passes = 0, failures = 0;
    std::cout << "\n==== Summary (category: " << category << ") ====" << std::endl;
    for (int i = 0; i < runner.getNumResults(); ++i)
    {
        const auto* r = runner.getResult (i);
        passes   += r->passes;
        failures += r->failures;
        std::cout << (r->failures == 0 ? "[ OK ] " : "[FAIL] ") << r->unitTestName << " / " << r->subcategoryName
                  << "  (" << r->passes << " checks passed, " << r->failures << " failed)" << std::endl;
    }
    std::cout << "\nTotal: " << passes << " checks passed, " << failures << " failed" << std::endl;
    return failures == 0 ? 0 : 1;
}
