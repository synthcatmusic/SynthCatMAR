#include "../DSP/Analysis/AnalysisCapture.h"
#include <array>
#include <thread>

namespace
{
    template <class Check>
    void runCaptureChecks (Check check)
    {
        using namespace synthcat::dsp;
        AnalysisCapture queue;
        std::array<AnalysisSample, 16> out {};
        const float l[] = {1,2,3,4,5,6}, r[] = {-1,-2,-3,-4,-5,-6};
        check (!queue.begin (l, r, 2), "unprepared capture rejected");
        check (!queue.prepare (3), "non-power-of-two rejected");
        check (queue.prepare (4), "prepare capacity four");
        check (queue.begin (l, r, 3), "capture input");
        check (queue.pop (out.data(), out.size()) == 0, "unpaired input is invisible");
        check (!queue.begin (l, r, 1), "nested capture rejected");
        check (queue.finish (r, l, 3), "capture output");
        check (queue.pop (out.data(), 2) == 2, "partial pop");
        check (out[0].position == 0 && out[0].preL == 1 && out[0].preR == -1 && out[0].postL == -1 && out[0].postR == 1, "paired stereo values");
        check (queue.begin (l, nullptr, 6), "oversized mono block");
        check (queue.finish (r, nullptr, 6), "finish oversized block");
        check (queue.droppedSamples() == 3, "overflow count");
        check (queue.pop (out.data(), out.size()) == 4, "wrapped pop");
        check (out[0].position == 2 && out[1].position == 3 && out[3].position == 5, "FIFO positions across wrap");
        check (out[1].preL == out[1].preR && out[1].postL == out[1].postR, "mono duplication");
        check (queue.begin (l, r, 2) && queue.finish (r, l, 2), "resume after drop");
        check (queue.pop (out.data(), out.size()) == 2 && out[0].position == 9, "explicit gap after overflow");
        check (queue.begin (l, r, 2) && !queue.finish (l, nullptr, 2), "reject mismatched post channels");
        check (queue.pop (out.data(), out.size()) == 0 && queue.droppedSamples() == 5, "failed pair never published");
        check (queue.prepare (64) && queue.droppedSamples() == 0, "quiescent reset");

        constexpr std::uint32_t total = 1000000;
        std::atomic<bool> done { false };
        std::thread producer ([&]
        {
            std::array<float, 13> pre {}, post {};
            for (std::uint32_t pos = 0; pos < total;)
            {
                const auto n = std::min (1u + pos%13u, total-pos);
                for (std::uint32_t i = 0; i < n; ++i)
                {
                    pre[i] = static_cast<float> (pos+i); post[i] = -pre[i];
                }
                queue.begin (pre.data(), nullptr, n);
                queue.finish (post.data(), nullptr, n);
                pos += n;
                if (pos%31u == 0) std::this_thread::yield();
            }
            done.store (true, std::memory_order_release);
        });
        std::uint64_t seen = 0, previous = 0;
        bool coherent = true;
        auto drain = [&]
        {
            const auto n = queue.pop (out.data(), out.size());
            for (std::size_t i = 0; i < n; ++i)
            {
                const auto& s = out[i];
                coherent = coherent && (seen == 0 || s.position > previous)
                    && s.position < total && s.preL == static_cast<float> (s.position)
                    && s.preR == s.preL && s.postL == -s.preL && s.postR == s.postL;
                previous = s.position; ++seen;
            }
            return n;
        };
        while (!done.load (std::memory_order_acquire)) if (drain() == 0) std::this_thread::yield();
        producer.join();
        while (drain() != 0) {}
        check (seen > 0 && coherent, "concurrent paired samples remain coherent and ordered");
        check (seen + queue.droppedSamples() == total, "concurrent accounting exact");
    }
}

#ifdef SYNTHCAT_CAPTURE_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runCaptureChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class AnalysisCaptureTests final : public synthcat::test::SynthCatTest
{
public:
    AnalysisCaptureTests() : SynthCatTest ("Phase 4: analysis capture") {}
    void runTest() override
    {
        begin ("Paired SPSC capture and concurrent accounting");
        runCaptureChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static AnalysisCaptureTests analysisCaptureTests;
#endif
