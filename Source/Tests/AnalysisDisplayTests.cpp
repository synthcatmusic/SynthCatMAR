#include "../DSP/Analysis/AnalysisDisplay.h"
#include <limits>

namespace
{
    template <class Check>
    void runDisplayChecks (Check check)
    {
        using namespace synthcat::dsp;
        ScopeTrace trace;
        const float l[] = {1, 0, 1, 1}, r[] = {0, 1, 1, -1};
        makeScopeTrace (trace, l, r, 4);
        check (trace.count == 4, "short frame count");
        check (trace.points[0].side == -0.5f && trace.points[0].mid == 0.5f, "left diagonal");
        check (trace.points[1].side == 0.5f && trace.points[1].mid == 0.5f, "right diagonal");
        check (trace.points[2].side == 0.0f && trace.points[2].mid == 1.0f, "mono vertical");
        check (trace.points[3].side == -1.0f && trace.points[3].mid == 0.0f, "antiphase horizontal");
        makeScopeTrace (trace, l, nullptr, 4);
        check (trace.points[0].side == 0.0f && trace.points[0].mid == 1.0f, "mono input");
        makeScopeTrace (trace, nullptr, nullptr, 4);
        check (trace.count == 0, "null input");
        std::vector<float> longFrame (32768, 0.0f);
        longFrame.back() = 0.75f;
        makeScopeTrace (trace, longFrame.data(), nullptr, longFrame.size());
        check (trace.count == 1024 && trace.points.back().mid == 0.75f && trace.points.front().mid == 0.0f, "latest consecutive samples");
        OctaveSmoother s;
        std::vector<float> db (16385, -30.0f);
        db[0] = 100.0f;
        for (int d : { 0, 12, 6, 3 })
        {
            s.prepare (db.data(), db.size(), d);
            check (std::abs (s.value (1)+30.0) < 1e-9, "DC excluded");
            check (std::abs (s.value (5000)+30.0) < 1e-9, "flat spectrum preserved");
            check (std::abs (s.value (db.size()-1)+30.0) < 1e-9, "Nyquist edge normalized");
        }
        db.assign (16385, -160.0f);
        db[1] = 0.0f; db[5000] = -20.0f; db[16384] = -40.0f;
        for (int d : { 12, 6, 3 })
        {
            s.prepare (db.data(), db.size(), d);
            for (std::size_t k : { 1u, 2u, 100u, 5000u, 5100u, 16384u })
            {
                const auto ratio = std::exp2 (0.5/static_cast<double> (d));
                const auto lo = std::max<std::size_t> (1, static_cast<std::size_t> (std::ceil (k/ratio)));
                const auto hi = std::min (db.size()-1, static_cast<std::size_t> (std::floor (k*ratio)));
                double sum = 0.0;
                for (auto i = lo; i <= hi; ++i) sum += std::pow (10.0, db[i]/10.0);
                const auto expected = 10.0*std::log10 (std::max (sum/static_cast<double> (hi-lo+1), 1e-16));
                check (std::abs (s.value (k)-expected) < 1e-9, "direct power reference");
            }
        }
        check (s.value (0) == SpectrumAnalysis::floorDb && s.value (db.size()) == SpectrumAnalysis::floorDb, "invalid bins");
        db[10] = std::numeric_limits<float>::quiet_NaN();
        s.prepare (db.data(), db.size(), 0);
        check (std::isfinite (s.value (10)) && s.value (10) <= -159.0, "invalid values sanitized");
    }
}

#ifdef SYNTHCAT_DISPLAY_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runDisplayChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class AnalysisDisplayTests final : public synthcat::test::SynthCatTest
{
public:
    AnalysisDisplayTests() : SynthCatTest ("Phase 4: analysis display") {}
    void runTest() override
    {
        begin ("Scope geometry and fractional-octave power smoothing");
        runDisplayChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static AnalysisDisplayTests analysisDisplayTests;
#endif
