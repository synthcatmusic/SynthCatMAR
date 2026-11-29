#include "../DSP/Analysis/MonitorMatrix.h"
#include <array>

namespace
{
    template <class Check>
    void runMonitorChecks (Check check)
    {
        using namespace synthcat::dsp;
        MonitorMatrix m;
        std::array<float, 960> l {}, r {};
        auto fill = [&] (float a, float b) { l.fill (a); r.fill (b); };
        auto run = [&] (MonitorMode mode) { m.process (l.data(), r.data(), 960, mode); };
        m.prepare (48000);
        fill (0.75f, -0.25f); run (MonitorMode::Stereo);
        check (l.front() == 0.75f && r.back() == -0.25f && !m.active(), "stereo unchanged");
        fill (0.75f, -0.25f); run (MonitorMode::Mid);
        check (std::abs (l.front()-(0.75f-0.5f/960)) < 1e-6f, "smooth first sample");
        check (l.back() == 0.25f && r.back() == 0.25f && m.active(), "mid dual mono");
        fill (0.75f, -0.25f); run (MonitorMode::Side);
        check (l.back() == 0.5f && r.back() == 0.5f, "side dual mono");
        fill (0.75f, 0.75f); run (MonitorMode::Side);
        check (l.back() == 0.0f && r.back() == 0.0f, "mono vanishes in side");
        fill (0.75f, -0.75f); run (MonitorMode::Mid);
        check (l.back() == 0.0f && r.back() == 0.0f, "antiphase vanishes in mid");
        fill (0.75f, -0.25f); run (MonitorMode::Stereo);
        check (l.back() == 0.75f && r.back() == -0.25f && !m.active(), "return to exact stereo");
        m.prepare (48000); fill (0.75f, -0.25f); run (MonitorMode::Mid);
        const auto wholeL = l, wholeR = r;
        m.prepare (48000); fill (0.75f, -0.25f);
        for (int pos = 0; pos < 960; pos += 127)
            m.process (l.data()+pos, r.data()+pos, std::min (127, 960-pos), MonitorMode::Mid);
        check (l == wholeL && r == wholeR, "block-size independence");
        m.reset(); fill (0.75f, -0.25f); run (MonitorMode::Stereo);
        check (l.front() == 0.75f && r.front() == -0.25f && !m.active(), "immediate safe reset");
        fill (0.75f, -0.25f); m.process (l.data(), nullptr, 960, MonitorMode::Side);
        check (l.back() == 0.75f && !m.active(), "mono pass-through");
        fill (0.75f, -0.25f); run (static_cast<MonitorMode> (99));
        check (l.back() == 0.75f && r.back() == -0.25f, "invalid mode safe");
        m.prepare (96000); fill (0.75f, -0.25f); run (MonitorMode::Mid);
        check (std::abs (l.back()-0.5f) < 1e-6f, "ramp duration scales with sample rate");
        fill (0.75f, -0.25f); run (MonitorMode::Mid);
        check (l.back() == 0.25f && r.back() == 0.25f, "96 kHz ramp completes");
    }
}

#ifdef SYNTHCAT_MONITOR_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runMonitorChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class MonitorMatrixTests final : public synthcat::test::SynthCatTest
{
public:
    MonitorMatrixTests() : SynthCatTest ("Phase 4: audition matrix") {}
    void runTest() override
    {
        begin ("Mid/Side routing and smooth transitions");
        runMonitorChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static MonitorMatrixTests monitorMatrixTests;
#endif
