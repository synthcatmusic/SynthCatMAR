#include "../DSP/Saturation/SaturationCore.h"
#include "SaturationGolden.h"
#include <array>
#include <limits>

namespace
{
    template <class Check>
    void runSaturationChecks (Check check)
    {
        using namespace synthcat::dsp;
        constexpr double pi = 3.14159265358979323846;
        constexpr std::size_t n = 4096;
        constexpr std::array<SaturationModel, 4> models { SaturationModel::Tube, SaturationModel::Tape,
                                                         SaturationModel::Transformer, SaturationModel::Clean };
        std::size_t row = 0;
        for (auto model : models)
        {
            check (saturate (0, model) == 0, "zero maps to zero");
            check (std::abs (saturate (1e-6, model)/1e-6-1) < 1e-6, "unity small-signal slope");
            check (saturate (std::numeric_limits<double>::quiet_NaN(), model) == 0
                && saturate (std::numeric_limits<double>::infinity(), model) == 0
                && saturate (-std::numeric_limits<double>::infinity(), model) == 0, "nonfinite sanitized");
            check (saturate (std::numeric_limits<double>::denorm_min(), model) == 0, "subnormal suppressed");
            check (saturate (std::numeric_limits<double>::max(), model) == saturate (32, model)
                && saturate (-std::numeric_limits<double>::max(), model) == saturate (-32, model), "huge finite inputs bounded");
            double previous = saturate (-32, model);
            for (int i = -2047; i <= 2048; ++i)
            {
                const double x = static_cast<double> (i)/64.0, y = saturate (x, model);
                check (std::isfinite (y) && std::abs (y) <= 1.571 && y >= previous-1e-14, "finite monotonic bounded transfer");
                previous = y;
            }
            for (double x : {0.01, 0.1, 0.5, 1.0, 4.0})
            {
                const auto even = saturate (x, model)+saturate (-x, model);
                check (model == SaturationModel::Tube ? even < 0 : std::abs (even) < 1e-14, "model parity");
            }
            for (double amplitude : {0.25, 1.0, 2.0})
            {
                std::array<double, 10> re {}, im {};
                for (std::size_t i = 0; i < n; ++i)
                {
                    const double p = 2*pi*static_cast<double> (i)/static_cast<double> (n);
                    const double y = saturate (amplitude*std::sin (p), model);
                    for (std::size_t k = 0; k < re.size(); ++k)
                    {
                        re[k] += y*std::cos (p*static_cast<double> (k));
                        im[k] -= y*std::sin (p*static_cast<double> (k));
                    }
                }
                const auto& g = synthcat::test::saturationGolden[row++];
                const double fundamental = 2*std::hypot (re[1], im[1])/static_cast<double> (n);
                check (std::abs (re[0]/static_cast<double> (n)-g[0]) < 2e-12, "DC vs NumPy reference");
                check (std::abs (fundamental-g[1]) < 2e-12, "fundamental vs NumPy reference");
                for (std::size_t k = 2; k < re.size(); ++k)
                    check (std::abs (2*std::hypot (re[k], im[k])/static_cast<double> (n)/fundamental-g[k]) < 2e-12,
                           "harmonic amplitude ratio vs NumPy reference");
            }
            std::array<float, 4099> a {}, b {};
            for (std::size_t i = 0; i < a.size(); ++i)
                a[i] = static_cast<float> (2*std::sin (0.17*static_cast<double> (i)));
            b = a;
            saturateBlock (a.data(), a.size(), model);
            for (std::size_t i = 0; i < b.size(); i += 127)
                saturateBlock (b.data()+i, std::min (std::size_t {127}, b.size()-i), model);
            check (a == b, "partition independent");
            saturateBlock (b.data(), 0, model);
            saturateBlock (nullptr, 100, model);
            check (a == b, "empty/null blocks safe");
        }
        check (saturate (0.25, static_cast<SaturationModel> (99)) == 0.25, "invalid model dry fallback");
        for (std::size_t i = 0; i < models.size(); ++i)
            for (std::size_t j = i+1; j < models.size(); ++j)
                check (std::max (std::abs (saturate (1, models[i])-saturate (1, models[j])),
                                 std::abs (saturate (-2, models[i])-saturate (-2, models[j]))) > 0.01, "distinct model transfer");
    }
}

#ifdef SYNTHCAT_SATURATION_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runSaturationChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
#include "AllocationTracker.h"
class SaturationCoreTests final : public synthcat::test::SynthCatTest
{
public:
    SaturationCoreTests() : SynthCatTest ("Phase 5: saturation core") {}
    void runTest() override
    {
        begin ("Transfer invariants, independent harmonic reference, block partition");
        runSaturationChecks ([this](bool ok, const char* message) { expect (ok, message); });
        begin ("Fixed-model kernel allocation tracking");
        if (!synthcat::test::trackingAvailable()) { skip ("Allocation tracker unavailable"); return; }
        using namespace synthcat::dsp;
        std::array<float, 2048> samples {};
        for (auto model : {SaturationModel::Tube, SaturationModel::Tape, SaturationModel::Transformer, SaturationModel::Clean})
        {
            samples.fill (0.7f);
            synthcat::test::ScopedAllocationCounter counter;
            saturateBlock (samples.data(), samples.size(), model);
            const auto allocations = counter.finish();
            expect (allocations == 0, "No tracked allocations in saturation kernel");
        }
    }
};
static SaturationCoreTests saturationCoreTests;
#endif
