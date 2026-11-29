#include "../DSP/Analysis/ScopeHistory.h"
#include <limits>

namespace
{
    template <class Check>
    void runScopeHistoryChecks (Check check)
    {
        using namespace synthcat::dsp;
        ScopeHistory h;
        ScopeTrace t;
        t.count = 1; t.points[0] = { 0.05f, 0.1f };
        check (h.size() == 0 && h.autoGain (0) == 1.0f, "empty history");
        h.push (t, 0);
        check (h.size() == 1 && std::abs (h.autoGain (0)-8.5f) < 1e-5f, "quiet signal enlarged");
        check (h.at (0).trace.points[0].mid == 0.1f, "unscaled coordinates retained");
        check (ScopeHistory::opacity (0) > ScopeHistory::opacity (100), "decay");
        check (ScopeHistory::opacity (350) == 0.0f && ScopeHistory::opacity (-1) == 0.0f, "expiry and invalid age");
        check (h.autoGain (350) == 1.0f, "expired trace not used");
        t.points[0] = { 0.001f, 0.001f }; h.push (t, 400);
        check (h.autoGain (400) == 16.0f, "gain capped");
        t.points[0] = { 0.0f, 1.0f }; h.push (t, 450);
        check (h.autoGain (450) == 1.0f, "full scale not amplified");
        for (int i = 0; i < 10; ++i) h.push (t, 500+i);
        check (h.size() == 8 && h.at (0).timeMs == 502 && h.at (7).timeMs == 509, "bounded chronological ring");
        h.push (t, 100);
        check (h.size() == 1 && h.at (0).timeMs == 100, "time reversal clears history");
        h.clear(); t.count = 0; h.push (t, 200);
        check (h.size() == 0, "empty trace ignored");
        t.count = 1; t.points[0] = { std::numeric_limits<float>::quiet_NaN(), 1.0f };
        h.push (t, 200);
        check (h.autoGain (200) == 1.0f, "nonfinite point ignored");
        h.clear(); check (h.size() == 0, "explicit reset");
    }
}

#ifdef SYNTHCAT_SCOPE_HISTORY_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runScopeHistoryChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class ScopeHistoryTests final : public synthcat::test::SynthCatTest
{
public:
    ScopeHistoryTests() : SynthCatTest ("Phase 4: scope persistence and zoom") {}
    void runTest() override
    {
        begin ("Bounded scope history, scale and decay");
        runScopeHistoryChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static ScopeHistoryTests scopeHistoryTests;
#endif
