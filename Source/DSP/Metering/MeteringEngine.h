#pragma once

#include <atomic>
#include <cstdint>

#include "../ClippingDetector/ClipDetector.h"
#include "../LockFreeSnapshot.h"
#include "../LoudnessMeter/LoudnessMeter.h"
#include "../TruePeakMeter/TruePeakInterpolator.h"
#include "LoudnessHistory.h"

namespace synthcat::dsp
{
    /** Everything the GUI shows. Plain data (copied through a lock-free mailbox).
        Loudness / level values are -infinity when there is no signal; the *Valid flags say whether the
        measurement window has been filled since the last reset. */
    struct MeterSnapshot
    {
        static constexpr int kChannels = 2;

        uint32_t sequence = 0;                   // 0 = nothing published yet
        int32_t  numChannels = 2;
        double   elapsedSeconds = 0.0;           // time measured since the last reset

        float momentaryLufs = 0, shortTermLufs = 0, integratedLufs = 0, loudnessRangeLu = 0;
        float momentaryMaxLufs = 0, shortTermMaxLufs = 0;
        bool  momentaryValid = false, shortTermValid = false, integratedValid = false;
        bool  integratedGateExact = true;
        bool  rangeValid = false, rangeStable = false;

        float rms400Db[kChannels] = { 0, 0 };    // per channel, unweighted, dBFS
        float rms3sDb = 0, rmsIntegratedDb = 0;  // mean of channel powers, dBFS
        float samplePeakHoldDb[kChannels] = { 0, 0 };   // since reset, dBFS
        float truePeakHoldDb[kChannels]   = { 0, 0 };   // since reset, dBTP
        float samplePeak3sDb = 0;
        float crest3sDb = 0, crestIntegratedDb = 0;     // sample peak - RMS, dB
        bool  crest3sValid = false, crestIntegratedValid = false;

        uint64_t clippedSamples[kChannels] = { 0, 0 };
        uint64_t clipEvents[kChannels] = { 0, 0 };
        uint64_t interSampleOverEvents[kChannels] = { 0, 0 };
        float    overThresholdDb = 0;
    };

    /** Measurement-only analysis stage. It reads the audio (const pointers) and never changes it.

        Threads: prepare() on the message thread; process() on the audio thread; readSnapshot(),
        requestReset(), setOverThresholdDb() and the history getters on the message thread.
        process() performs no allocation, no locking and no I/O. */
    class MeteringEngine
    {
    public:
        static constexpr int kMaxChannels = LoudnessMeter::kMaxChannels;

        void prepare (double sampleRate, int numChannels);

        /** Reads `numChannels` channels (must equal the prepared count, otherwise the call is ignored). */
        void process (const float* const* channels, int numChannels, int numSamples) noexcept;

        /** Resets loudness integration, LRA, maxima, peak holds, clip counters and history. Thread-safe. */
        void requestReset() noexcept { resetCounter.fetch_add (1, std::memory_order_relaxed); }

        /** Threshold for sample overs and inter-sample overs, in dBFS / dBTP (<= 0). Thread-safe. */
        void setOverThresholdDb (float db) noexcept { overThresholdDb.store (db, std::memory_order_relaxed); }

        /** Newest snapshot. Returns true if it is newer than the previous call. Single reader thread. */
        bool readSnapshot (MeterSnapshot& out) noexcept { return mailbox.read (out); }

        const LoudnessHistory& getHistory() const noexcept { return history; }
        const LoudnessMeter&   getLoudnessMeter() const noexcept { return loudness; }
        double getSampleRate() const noexcept { return sampleRate; }

    private:
        void resetAll() noexcept;
        void publish() noexcept;
        void pushHistoryPoint() noexcept;

        double sampleRate = 48000.0;
        int    numChannels = 2;
        bool   prepared = false;

        LoudnessMeter loudness;
        TruePeakInterpolator interpolators[kMaxChannels];
        ClipDetector clip[kMaxChannels];

        float samplePeakHold[kMaxChannels] {};
        float truePeakHold[kMaxChannels] {};
        float hopTruePeak = 0.0f;

        std::atomic<uint32_t> resetCounter { 0 };
        std::atomic<float>    overThresholdDb { 0.0f };
        uint32_t lastResetCounter = 0;
        uint32_t sequence = 0;

        TripleBuffer<MeterSnapshot> mailbox;
        LoudnessHistory history;
    };
}
