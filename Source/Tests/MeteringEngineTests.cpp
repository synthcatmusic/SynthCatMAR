#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

#include "AllocationTracker.h"
#include "DSP/LockFreeSnapshot.h"
#include "DSP/Metering/MeteringEngine.h"
#include "EbuCases.h"
#include "HistoryStress.h"
#include "SynthCatTest.h"
#include "TestUtils.h"

namespace
{
    using namespace synthcat;
    using namespace synthcat::test;
    using synthcat::dsp::MeteringEngine;
    using synthcat::dsp::MeterSnapshot;

    void feed (MeteringEngine& e, const ebu::Audio& a, int block, int channels = 2)
    {
        for (int pos = 0; pos < a.size(); pos += block)
        {
            const float* ch[2] = { a.left.data() + pos, a.right.data() + pos };
            e.process (ch, channels, std::min (block, a.size() - pos));
        }
    }

    MeterSnapshot snapshotOf (MeteringEngine& e)
    {
        MeterSnapshot s;
        e.readSnapshot (s);
        return s;
    }

    bool sameValues (const MeterSnapshot& a, const MeterSnapshot& b)
    {
        const auto eq = [] (float x, float y) { return x == y || (std::isnan (x) && std::isnan (y)); };
        bool ok = a.numChannels == b.numChannels && a.elapsedSeconds == b.elapsedSeconds
               && eq (a.momentaryLufs, b.momentaryLufs) && eq (a.shortTermLufs, b.shortTermLufs)
               && eq (a.integratedLufs, b.integratedLufs) && eq (a.loudnessRangeLu, b.loudnessRangeLu)
               && a.integratedGateExact == b.integratedGateExact
               && eq (a.momentaryMaxLufs, b.momentaryMaxLufs) && eq (a.shortTermMaxLufs, b.shortTermMaxLufs)
               && eq (a.rms3sDb, b.rms3sDb) && eq (a.rmsIntegratedDb, b.rmsIntegratedDb) && eq (a.samplePeak3sDb, b.samplePeak3sDb)
               && eq (a.crest3sDb, b.crest3sDb) && eq (a.crestIntegratedDb, b.crestIntegratedDb);
        for (int c = 0; c < 2; ++c)
            ok = ok && eq (a.rms400Db[c], b.rms400Db[c]) && eq (a.samplePeakHoldDb[c], b.samplePeakHoldDb[c])
                    && eq (a.truePeakHoldDb[c], b.truePeakHoldDb[c]) && a.clippedSamples[c] == b.clippedSamples[c]
                    && a.clipEvents[c] == b.clipEvents[c] && a.interSampleOverEvents[c] == b.interSampleOverEvents[c];
        return ok;
    }

    struct Payload { uint64_t v[8]; };
}

class MeteringEngineTests final : public synthcat::test::SynthCatTest
{
public:
    MeteringEngineTests() : SynthCatTest ("Phase 3: metering engine, clipping, history, lock-free snapshot") {}

    void runTest() override
    {
        testSnapshotLevels();
        testBlockSizeIndependence();
        testSampleClipCounters();
        testInterSampleOvers();
        testThresholdParameter();
        testResetRequest();
        testHistory();
        testHistoryWrapAround();
        testMonoEngine();
        testRobustness();
        testAudioIsNeverModified();
        testSnapshotMailboxStress();
        testConcurrentHistory();
        testNoAllocation();
        testCpuCost();
    }

private:
    void testSnapshotLevels()
    {
        begin ("Snapshot: loudness, peak, true peak, RMS and crest factor of a -23 dBFS sine");
        MeteringEngine e;
        e.prepare (48000.0, 2);
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 10.0, -23.0);
        feed (e, a, 480);
        const auto s = snapshotOf (e);

        expect (s.sequence > 0);
        expect (s.momentaryValid && s.shortTermValid && s.integratedValid && s.rangeValid && ! s.rangeStable);
        expectWithinAbsoluteError (s.integratedLufs, -23.0f, 0.1f);
        expectWithinAbsoluteError (s.shortTermLufs, -23.0f, 0.1f);
        expectWithinAbsoluteError (s.momentaryLufs, -23.0f, 0.1f);
        for (int c = 0; c < 2; ++c)
        {
            expectWithinAbsoluteError (s.samplePeakHoldDb[c], -23.0f, 0.01f);
            expectWithinAbsoluteError (s.truePeakHoldDb[c], -23.0f, 0.05f);
            expectWithinAbsoluteError (s.rms400Db[c], -26.0103f, 0.01f);
            expectEquals ((int) s.clippedSamples[c], 0);
        }
        expectWithinAbsoluteError (s.rms3sDb, -26.0103f, 0.01f);
        expectWithinAbsoluteError (s.rmsIntegratedDb, -26.0103f, 0.01f);
        expect (s.crest3sValid && s.crestIntegratedValid);
        expectWithinAbsoluteError (s.crest3sDb, 3.0103f, 0.02f);                // sine: peak / RMS = sqrt(2)
        expectWithinAbsoluteError (s.crestIntegratedDb, 3.0103f, 0.02f);
        expectWithinAbsoluteError ((float) s.elapsedSeconds, 10.0f, 0.01f);
    }

    void testBlockSizeIndependence()
    {
        begin ("Snapshots are identical for every host block size (loudness, peaks, true peak, counters)");
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 6.0, -20.0);
        ebu::appendTone (a, 4.0, -9.0, 7777.0);
        for (size_t i = 5000; i < 5040; ++i) a.left[i] = (i % 2) ? 1.0f : -1.0f;          // some clipping

        MeteringEngine ref;
        ref.prepare (48000.0, 2);
        feed (ref, a, 480);
        const auto r = snapshotOf (ref);

        for (int block : { 1, 13, 64, 1000, 4800, 10000 })
        {
            MeteringEngine e;
            e.prepare (48000.0, 2);
            feed (e, a, block);
            expect (sameValues (r, snapshotOf (e)), "block=" + juce::String (block));
        }
    }

    void testSampleClipCounters()
    {
        begin ("Sample clip counters: clipped samples and runs (events) per channel");
        MeteringEngine e;
        e.prepare (48000.0, 2);
        auto a = ebu::makeAudio();
        const float left[] = { 0.5f, 1.0f, 1.0f, 0.2f, 1.2f, 0.3f, 1.0f, -1.0f, -1.0f, 0.0f };
        for (float v : left) { a.left.push_back (v); a.right.push_back (0.1f); }
        ebu::appendSilence (a, 0.1);
        feed (e, a, 7);
        const auto s = snapshotOf (e);

        expectEquals ((int) s.clippedSamples[0], 6);                  // 1.0, 1.0, 1.2, 1.0, -1.0, -1.0
        expectEquals ((int) s.clipEvents[0], 3);                      // runs: [1.0 1.0] [1.2] [1.0 -1.0 -1.0]
        expectEquals ((int) s.clippedSamples[1], 0);
        expectEquals ((int) s.clipEvents[1], 0);
        expectWithinAbsoluteError (s.samplePeakHoldDb[0], 20.0f * std::log10 (1.2f), 1.0e-4f);
        expect (s.truePeakHoldDb[0] >= s.samplePeakHoldDb[0] - 1.0e-4f);
    }

    void testInterSampleOvers()
    {
        begin ("Inter-sample overs are counted separately from sample clipping");
        // fs/4 sine, amplitude 1.2, phase 45 deg: every sample is +-0.849 (below full scale) but the waveform reaches +1.58 dBTP
        const auto a = ebu::generateSineWithPhase (1.2, 12000.0, 45.0, 0.5);
        MeteringEngine e;
        e.prepare (48000.0, 2);
        feed (e, a, 480);
        const auto s = snapshotOf (e);

        for (int c = 0; c < 2; ++c)
        {
            expectEquals ((int) s.clippedSamples[c], 0, "no sample reaches 0 dBFS");
            expectEquals ((int) s.clipEvents[c], 0);
            // An event is one separate excursion: this signal has 2 half-cycles per 1/12000 s, and only the 10 ms fades
            // at both ends stay below full scale, so we expect a little under 12000 events in 0.5 s.
            expect (s.interSampleOverEvents[c] > 10000 && s.interSampleOverEvents[c] <= 12000,
                    "inter-sample over events: " + juce::String ((int) s.interSampleOverEvents[c]));
            expect (s.samplePeakHoldDb[c] < -1.0f, "sample peak " + juce::String (s.samplePeakHoldDb[c]));
            expectWithinAbsoluteError (s.truePeakHoldDb[c], 20.0f * std::log10 (1.2f), 0.1f);
        }

        // The same signal at a lower amplitude has no over of either kind.
        const auto quiet = ebu::generateSineWithPhase (0.9, 12000.0, 45.0, 0.5);
        MeteringEngine q;
        q.prepare (48000.0, 2);
        feed (q, quiet, 480);
        const auto sq = snapshotOf (q);
        expectEquals ((int) (sq.clipEvents[0] + sq.interSampleOverEvents[0]), 0);
    }

    void testThresholdParameter()
    {
        begin ("Over threshold: counts samples at or above the selected level (e.g. -3 dBFS)");
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 1.0, -2.0, 1000.0);                       // peaks at -2 dBFS

        MeteringEngine atZero, atMinus3;
        atZero.prepare (48000.0, 2);   atZero.setOverThresholdDb (0.0f);
        atMinus3.prepare (48000.0, 2); atMinus3.setOverThresholdDb (-3.0f);
        feed (atZero, a, 480);
        feed (atMinus3, a, 480);

        expectEquals ((int) snapshotOf (atZero).clippedSamples[0], 0);
        expect (snapshotOf (atMinus3).clippedSamples[0] > 0, "samples above -3 dBFS must be counted");
        expectWithinAbsoluteError (snapshotOf (atMinus3).overThresholdDb, -3.0f, 1.0e-6f);
    }

    void testResetRequest()
    {
        begin ("Reset request clears loudness, maxima, peak holds, counters and history together");
        MeteringEngine e;
        e.prepare (48000.0, 2);
        auto loud = ebu::makeAudio();
        ebu::appendTone (loud, 5.0, -3.0);
        loud.left[100] = 1.0f;
        feed (e, loud, 480);
        expect (snapshotOf (e).clippedSamples[0] > 0 && e.getHistory().getNumWritten() >= 49);

        e.requestReset();
        auto quiet = ebu::makeAudio();
        ebu::appendTone (quiet, 1.0, -23.0);
        feed (e, quiet, 480);
        const auto s = snapshotOf (e);

        expectWithinAbsoluteError ((float) s.elapsedSeconds, 1.0f, 0.02f);
        expectEquals ((int) s.clippedSamples[0], 0);
        expectWithinAbsoluteError (s.samplePeakHoldDb[0], -23.0f, 0.01f);        // the -3 dBFS peak is forgotten
        expectWithinAbsoluteError (s.momentaryMaxLufs, -23.0f, 0.1f);
        expect (! s.shortTermValid, "short-term window must refill after a reset");
        expect (e.getHistory().getNumWritten() <= 11, "history restarts: " + juce::String ((int) e.getHistory().getNumWritten()));
    }

    void testHistory()
    {
        begin ("History: one point per 100 ms, floor while windows fill, then the measured values");
        MeteringEngine e;
        e.prepare (48000.0, 2);
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 20.0, -23.0);
        feed (e, a, 480);

        std::vector<synthcat::dsp::LoudnessHistory::Point> pts ((size_t) synthcat::dsp::LoudnessHistory::kCapacity);
        const int n = e.getHistory().copyLatest (pts.data(), (int) pts.size());
        expectEquals (n, 200);
        expectEquals (pts[0].momentary, synthcat::dsp::LoudnessHistory::kFloorDb);       // before the 400 ms window is full
        expectWithinAbsoluteError (pts[(size_t) n - 1].momentary, -23.0f, 0.1f);
        expectWithinAbsoluteError (pts[(size_t) n - 1].shortTerm, -23.0f, 0.1f);
        expectWithinAbsoluteError (pts[(size_t) n - 1].truePeak, -23.0f, 0.05f);
        expectEquals (pts[10].shortTerm, synthcat::dsp::LoudnessHistory::kFloorDb);      // short-term not valid before 3 s
    }

    void testHistoryWrapAround()
    {
        begin ("History ring wraps correctly after more than 10 minutes");
        MeteringEngine e;
        e.prepare (8000.0, 2);                                        // low rate keeps this long run cheap
        auto minute = ebu::makeAudio (8000.0);
        ebu::appendTone (minute, 60.0, -23.0);
        for (int m = 0; m < 11; ++m)
            feed (e, minute, 800);

        expectEquals ((int) e.getHistory().getNumWritten(), 6600);
        std::vector<synthcat::dsp::LoudnessHistory::Point> pts ((size_t) synthcat::dsp::LoudnessHistory::kCapacity);
        const int n = e.getHistory().copyLatest (pts.data(), (int) pts.size());
        expectEquals (n, synthcat::dsp::LoudnessHistory::kCapacity - 64);
        expectWithinAbsoluteError (pts[(size_t) n - 1].shortTerm, -23.0f, 0.3f);
        expectWithinAbsoluteError (pts[0].shortTerm, -23.0f, 0.3f);
    }

    void testMonoEngine()
    {
        begin ("Mono engine: one channel measured, the unused channel reports no signal");
        MeteringEngine e;
        e.prepare (48000.0, 1);
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 8.0, -23.0);
        feed (e, a, 480, 1);
        const auto s = snapshotOf (e);
        expectEquals (s.numChannels, 1);
        expectWithinAbsoluteError (s.integratedLufs, -23.0f - 3.0103f, 0.1f);          // single centre channel
        expectWithinAbsoluteError (s.samplePeakHoldDb[0], -23.0f, 0.01f);
        expect (std::isinf (s.samplePeakHoldDb[1]) && s.samplePeakHoldDb[1] < 0.0f);

        // a call with the wrong channel count is ignored rather than misinterpreted
        MeteringEngine before;
        before.prepare (48000.0, 1);
        const float* ch[2] = { a.left.data(), a.right.data() };
        before.process (ch, 2, 480);
        expectEquals ((int) snapshotOf (before).sequence, 0);
    }

    void testRobustness()
    {
        begin ("NaN / Inf / enormous input values leave the engine usable");
        MeteringEngine e;
        e.prepare (48000.0, 2);
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 2.0, -23.0);
        for (int i = 500; i < 700; ++i) { a.left[(size_t) i] = (i % 2) ? INFINITY : std::nanf (""); a.right[(size_t) i] = 3.0e38f; }
        ebu::appendTone (a, 6.0, -23.0);
        feed (e, a, 480);
        const auto s = snapshotOf (e);
        expect (std::isfinite (s.momentaryLufs) && std::isfinite (s.integratedLufs) && std::isfinite (s.samplePeakHoldDb[0])
                && std::isfinite (s.truePeakHoldDb[0]) && std::isfinite (s.rms3sDb));
        expectWithinAbsoluteError (s.momentaryLufs, -23.0f, 0.1f);
    }

    void testAudioIsNeverModified()
    {
        begin ("Metering never modifies the audio it observes (bit-exact)");
        MeteringEngine e;
        e.prepare (48000.0, 2);
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 3.0, -6.0, 440.0);
        a.left[10] = 2.5f; a.right[20] = -3.0f;
        const auto original = a;
        feed (e, a, 333);
        expect (a.left == original.left && a.right == original.right);
    }

    void testSnapshotMailboxStress()
    {
        begin ("Lock-free snapshot mailbox never delivers a torn or out-of-order value (two threads, 1.5 s)");
        synthcat::dsp::TripleBuffer<Payload> box;
        std::atomic<bool> stop { false };
        std::atomic<uint64_t> published { 0 };

        std::thread writer ([&]
        {
            uint64_t n = 0;
            while (! stop.load())
            {
                ++n;
                auto& p = box.beginWrite();
                for (auto& x : p.v) x = n;
                box.publish();
                published.store (n);
            }
        });

        uint64_t last = 0, reads = 0, torn = 0, backwards = 0;
        const auto end = juce::Time::getMillisecondCounter() + 1500;
        while (juce::Time::getMillisecondCounter() < end)
        {
            Payload p;
            box.read (p);
            for (auto x : p.v) if (x != p.v[0]) ++torn;
            if (p.v[0] < last) ++backwards;
            last = p.v[0];
            ++reads;
        }
        stop = true;
        writer.join();

        expectEquals ((int) torn, 0, "torn reads");
        expectEquals ((int) backwards, 0, "values going backwards");
        expect (reads > 1000 && published.load() > 1000, "stress run too short: " + juce::String ((int) reads) + " reads");
    }

    void testConcurrentHistory()
    {
        begin ("Concurrent history copies are coherent across overwrite and reset");
        const auto result = synthcat::test::stressLoudnessHistory();
        logMessage ("  coherent copies=" + juce::String (result.accepted)
                    + ", contention rejections=" + juce::String (result.rejected));
        expect (result.accepted > 0 && result.rejected > 0, "stress must exercise publication and contention");
        expectEquals (result.inconsistent, 0);
    }

    void testCpuCost()
    {
        begin ("CPU cost of the complete metering engine (real-time factor = processing time / audio time)");
        for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            MeteringEngine e;
            e.prepare (fs, 2);
            auto a = ebu::makeAudio (fs);
            ebu::appendTone (a, 10.0, -14.0, 997.0);

            const auto t0 = juce::Time::getHighResolutionTicks();
            feed (e, a, 512);
            const double seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
            const double factor = seconds / 10.0;
            logMessage ("  fs=" + juce::String (fs) + " stereo: " + juce::String (factor * 100.0, 2) + " % of one core ("
                        + juce::String (e.getLoudnessMeter().getSliceLength()) + "-sample slices)");
            expect (factor < 0.5, "metering is far too expensive at fs=" + juce::String (fs));   // generous: shared CI machines vary
        }
    }

    void testNoAllocation()
    {
        begin ("MeteringEngine::process performs no heap allocation (incl. resets, thresholds, bad input)");
        if (! synthcat::test::trackingAvailable())
        {
            skip ("allocation tracking is not available on this platform/build");
            return;
        }
        logMessage ("  allocation tracking coverage: " + juce::String (synthcat::test::allocationCoverageDescription()));

        MeteringEngine e;
        e.prepare (48000.0, 2);
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 12.0, -6.0, 997.0);
        a.left[1000] = std::nanf ("");

        long allocations = 0;
        for (int pos = 0, block = 0; pos + 480 <= a.size(); pos += 480, ++block)
        {
            if (block % 100 == 50) e.requestReset();
            if (block % 70 == 0)   e.setOverThresholdDb (block % 140 == 0 ? 0.0f : -3.0f);

            const float* ch[2] = { a.left.data() + pos, a.right.data() + pos };
            MeterSnapshot s;
            synthcat::test::ScopedAllocationCounter counter;
            e.process (ch, 2, 480);
            allocations += counter.finish();
            e.readSnapshot (s);
        }
        expectEquals (allocations, 0L);
    }
};

static MeteringEngineTests meteringEngineTests;
