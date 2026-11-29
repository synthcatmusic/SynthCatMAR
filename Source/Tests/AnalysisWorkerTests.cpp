#include "../DSP/Analysis/AnalysisWorker.h"

namespace
{
    template <class Check>
    void runWorkerChecks (Check check)
    {
        using namespace synthcat::dsp;
        AnalysisAssembler a;
        check (a.prepare (48000), "prepare assembler");
        AnalysisFrame frame;
        int publications = 0;
        auto publish = [&](const AnalysisFrame& f) { frame = f; ++publications; };
        auto push = [&](std::uint64_t pos)
        {
            const float x = static_cast<float> (0.5 * std::sin (2.0 * SpectrumAnalysis::pi * static_cast<double> (pos%16)/16.0));
            a.push ({ pos, x, x, x*0.5f, -x*0.5f }, 0, publish);
        };
        for (std::uint64_t i = 0; i < 4095; ++i) push (i);
        check (publications == 0, "no partial frame");
        push (4095);
        check (publications == 1 && frame.valid && frame.endPosition == 4096, "first frame");
        check (std::abs (frame.spectrum[0][256]+6.0206f) < 0.001f, "pre spectrum");
        check (std::abs (frame.spectrum[3][256]+12.0412f) < 0.001f, "post spectrum");
        check (frame.preStereo.correlationValid && frame.preStereo.correlation > 0.999, "pre correlation");
        check (frame.postStereo.correlationValid && frame.postStereo.correlation < -0.999, "post correlation");
        for (std::uint64_t i = 4096; i < 6144; ++i) push (i);
        check (publications == 2 && frame.endPosition == 6144, "50 percent overlap");
        push (7000);
        check (publications == 3 && !frame.valid, "gap invalidates prior window");
        for (std::uint64_t i = 7001; i < 11095; ++i) push (i);
        check (publications == 3, "no frame across gap");
        push (11095);
        check (publications == 4 && frame.valid && frame.endPosition == 11096, "fresh contiguous frame");

        AnalysisWorker worker;
        check (worker.prepare (48000), "start worker");
        std::array<float, 4096> x {};
        x.fill (0.5f);
        worker.begin (x.data(), nullptr, 4096);
        worker.finish (x.data(), nullptr, 4096);
        const auto deadline = std::chrono::steady_clock::now()+std::chrono::seconds (5);
        bool received = false;
        while (std::chrono::steady_clock::now() < deadline)
        {
            worker.readSnapshot (frame);
            if (frame.valid) { received = true; break; }
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
        }
        check (received && frame.endPosition == 4096 && std::abs (frame.spectrum[0][0]+6.0206f) < 0.001f, "worker delivers calibrated frame");
        worker.stop(); worker.readSnapshot (frame);
        check (!frame.valid, "stop invalidates snapshot");
        check (!worker.prepare (0), "invalid rate rejected");
        check (worker.prepare (96000), "restart at new rate");
        worker.readSnapshot (frame);
        check (!frame.valid, "restart does not expose old frame");
        worker.stop();
    }
}

#ifdef SYNTHCAT_WORKER_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runWorkerChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class AnalysisWorkerTests final : public synthcat::test::SynthCatTest
{
public:
    AnalysisWorkerTests() : SynthCatTest ("Phase 4: analysis worker") {}
    void runTest() override
    {
        begin ("Contiguous overlapping FFT frames and worker lifecycle");
        runWorkerChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static AnalysisWorkerTests analysisWorkerTests;
#endif
