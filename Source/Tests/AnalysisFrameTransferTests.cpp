#include "../DSP/Analysis/AnalysisFrame.h"
#include "../DSP/LockFreeSnapshot.h"
#include <memory>
#include <thread>

namespace
{
    template <class Check>
    void runTransferChecks (Check check)
    {
        using namespace synthcat::dsp;
        auto a = std::make_unique<AnalysisFrame>();
        auto b = std::make_unique<AnalysisFrame>();
        a->valid = true; a->length = 1024; a->sampleRate = 44100;
        a->window = AnalysisWindow::Hamming; a->smoothed = true;
        a->endPosition = 17; a->dropped = 9;
        a->preStereo.correlationValid = true; a->preStereo.correlation = 0.5;
        a->preScope.count = 1; a->preScope.points[0] = {0.25f, 0.5f};
        for (std::size_t ch = 0; ch < 4; ++ch)
        {
            a->spectrum[ch].fill (static_cast<float> (ch+1)); a->peak[ch].fill (7.0f);
            b->spectrum[ch].fill (-99.0f); b->peak[ch].fill (-99.0f);
        }
        copyActiveAnalysisFrame (*b, *a);
        check (b->valid && b->length == 1024 && b->sampleRate == 44100 && b->window == AnalysisWindow::Hamming && b->smoothed, "configuration copied");
        check (b->endPosition == 17 && b->dropped == 9 && b->preStereo.correlationValid && b->preStereo.correlation == 0.5, "metadata copied");
        check (b->preScope.count == 1 && b->preScope.points[0].side == 0.25f && b->preScope.points[0].mid == 0.5f, "scope copied");
        bool prefixes = true, untouched = true;
        for (std::size_t ch = 0; ch < 4; ++ch)
        {
            prefixes = prefixes && b->spectrum[ch][512] == static_cast<float> (ch+1) && b->peak[ch][512] == 7.0f;
            untouched = untouched && b->spectrum[ch][513] == -99.0f && b->peak[ch].back() == -99.0f;
        }
        check (prefixes, "active bins copied including Nyquist");
        check (untouched, "inactive payload not copied");
        a->length = 32768; copyActiveAnalysisFrame (*b, *a);
        check (b->spectrum[3].back() == 4.0f && b->peak[0].back() == 7.0f, "maximum FFT payload");
        a->valid = false; copyActiveAnalysisFrame (*b, *a);
        check (!b->valid && b->preScope.count == 0 && !b->preStereo.correlationValid, "invalid frame clears metadata");
        a->valid = true; a->length = 99999; copyActiveAnalysisFrame (*b, *a);
        check (!b->valid, "invalid length rejected");
        auto mailbox = std::make_unique<TripleBuffer<AnalysisFrame>>();
        constexpr unsigned total = 3000;
        std::atomic<bool> done { false };
        std::thread producer ([&]
        {
            for (unsigned seq = 1; seq <= total; ++seq)
            {
                a->valid = true; a->length = seq%2 == 0 ? 32768u : 1024u; a->endPosition = seq;
                for (std::size_t ch = 0; ch < 4; ++ch)
                {
                    std::fill_n (a->spectrum[ch].begin(), a->length/2+1, static_cast<float> (seq*4+ch));
                    std::fill_n (a->peak[ch].begin(), a->length/2+1, static_cast<float> (-static_cast<int> (seq*4+ch)));
                }
                copyActiveAnalysisFrame (mailbox->beginWrite(), *a); mailbox->publish();
                if (seq%7 == 0) std::this_thread::yield();
            }
            done.store (true, std::memory_order_release);
        });
        std::uint64_t last = 0;
        bool coherent = true;
        auto read = [&]
        {
            if (!mailbox->readWith (*b, copyActiveAnalysisFrame)) return;
            const auto seq = b->endPosition;
            coherent = coherent && b->valid && seq > last && seq <= total && b->length == (seq%2 == 0 ? 32768u : 1024u);
            if (b->valid)
                for (std::size_t ch = 0; ch < 4; ++ch)
                    for (std::size_t k = 0; k <= b->length/2; ++k)
                        coherent = coherent && b->spectrum[ch][k] == static_cast<float> (seq*4+ch)
                            && b->peak[ch][k] == -static_cast<float> (seq*4+ch);
            last = seq;
        };
        while (!done.load (std::memory_order_acquire)) { read(); std::this_thread::yield(); }
        producer.join(); read();
        check (coherent && last == total, "concurrent active payload is coherent and final frame delivered");
        auto replacement = std::make_unique<AnalysisFrame>();
        check (!mailbox->readWith (*replacement, copyActiveAnalysisFrame) && replacement->endPosition == total && replacement->valid,
               "new reader destination receives current frame even without publication");
    }
}

#ifdef SYNTHCAT_TRANSFER_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runTransferChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class AnalysisFrameTransferTests final : public synthcat::test::SynthCatTest
{
public:
    AnalysisFrameTransferTests() : SynthCatTest ("Phase 4: active frame transfer") {}
    void runTest() override
    {
        begin ("Bounded active-bin copy and concurrent snapshot coherence");
        runTransferChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static AnalysisFrameTransferTests analysisFrameTransferTests;
#endif
