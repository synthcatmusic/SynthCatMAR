#include "MeteringEngine.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <juce_audio_basics/juce_audio_basics.h>      // ScopedNoDenormals

namespace synthcat::dsp
{
    namespace
    {
        constexpr float kNegInf = -std::numeric_limits<float>::infinity();

        inline float toDb (float linear) noexcept { return linear > 0.0f ? 20.0f * std::log10 (linear) : kNegInf; }
        inline float sanitise (float x) noexcept  { return std::abs (x) <= 1.0e18f ? x : 0.0f; }
    }

    void MeteringEngine::prepare (double sr, int channels)
    {
        sampleRate  = sr;
        numChannels = std::min (std::max (channels, 1), kMaxChannels);
        loudness.prepare (sr, numChannels);
        for (auto& i : interpolators)
            i.prepare (sr);
        resetAll();
        lastResetCounter = resetCounter.load (std::memory_order_relaxed);
        prepared = true;
    }

    void MeteringEngine::resetAll() noexcept
    {
        loudness.reset();
        for (auto& i : interpolators) i.reset();
        for (auto& c : clip) c.reset();
        for (int c = 0; c < kMaxChannels; ++c) samplePeakHold[c] = truePeakHold[c] = 0.0f;
        hopTruePeak = 0.0f;
        history.clear();
    }

    void MeteringEngine::process (const float* const* channels, int channelCount, int numSamples) noexcept
    {
        if (! prepared || channelCount != numChannels || numSamples <= 0)
            return;

        juce::ScopedNoDenormals noDenormals;

        const auto rc = resetCounter.load (std::memory_order_relaxed);
        if (rc != lastResetCounter)
        {
            lastResetCounter = rc;
            resetAll();
        }

        const float threshold = std::pow (10.0f, std::min (0.0f, overThresholdDb.load (std::memory_order_relaxed)) / 20.0f);

        int pos = 0;
        while (pos < numSamples)
        {
            const int seg = std::min (numSamples - pos, loudness.samplesUntilNextHop());

            const float* ptrs[kMaxChannels] {};
            for (int c = 0; c < numChannels; ++c)
                ptrs[c] = channels[c] + pos;

            loudness.process (ptrs, seg);

            for (int i = 0; i < seg; ++i)
                for (int c = 0; c < numChannels; ++c)
                {
                    const float x  = sanitise (ptrs[c][i]);
                    const float ax = std::abs (x);
                    samplePeakHold[c] = std::max (samplePeakHold[c], ax);

                    const auto frame = interpolators[c].process (x);
                    truePeakHold[c] = std::max (truePeakHold[c], frame.truePeak);
                    hopTruePeak = std::max (hopTruePeak, frame.truePeak);

                    clip[c].update (ax, frame.truePeak, frame.delayedSample, threshold);
                }

            pos += seg;
            if (loudness.consumeHopCompleted())
                pushHistoryPoint();
        }

        publish();
    }

    void MeteringEngine::pushHistoryPoint() noexcept
    {
        const auto& r = loudness.readings();
        history.push (r.momentaryValid ? (float) r.momentaryLufs : LoudnessHistory::kFloorDb,
                      r.shortTermValid ? (float) r.shortTermLufs : LoudnessHistory::kFloorDb,
                      toDb (hopTruePeak));
        hopTruePeak = 0.0f;
    }

    void MeteringEngine::publish() noexcept
    {
        const auto& r = loudness.readings();
        MeterSnapshot& s = mailbox.beginWrite();

        s.sequence = ++sequence;
        s.numChannels = numChannels;
        s.elapsedSeconds = r.elapsedSeconds;

        s.momentaryLufs = (float) r.momentaryLufs;   s.momentaryValid = r.momentaryValid;
        s.shortTermLufs = (float) r.shortTermLufs;   s.shortTermValid = r.shortTermValid;
        s.integratedLufs = (float) r.integratedLufs; s.integratedValid = r.integratedValid;
        s.integratedGateExact = r.integratedGateExact;
        s.loudnessRangeLu = (float) r.loudnessRangeLu;
        s.rangeValid = r.rangeValid;                 s.rangeStable = r.rangeStable;
        s.momentaryMaxLufs = (float) r.momentaryMaxLufs;
        s.shortTermMaxLufs = (float) r.shortTermMaxLufs;

        float peakAll = 0.0f;
        for (int c = 0; c < MeterSnapshot::kChannels; ++c)
        {
            const bool active = c < numChannels;
            s.rms400Db[c]         = active ? (float) r.rms400Db[c] : kNegInf;
            s.samplePeakHoldDb[c] = active ? toDb (samplePeakHold[c]) : kNegInf;
            s.truePeakHoldDb[c]   = active ? toDb (truePeakHold[c]) : kNegInf;
            s.clippedSamples[c]   = active ? clip[c].clippedSamples : 0;
            s.clipEvents[c]       = active ? clip[c].clipEvents : 0;
            s.interSampleOverEvents[c] = active ? clip[c].interSampleOverEvents : 0;
            if (active) peakAll = std::max (peakAll, samplePeakHold[c]);
        }

        s.rms3sDb = (float) r.rms3sDb;
        s.rmsIntegratedDb = (float) r.rmsIntegratedDb;
        s.samplePeak3sDb = (float) r.samplePeak3sDb;

        s.crest3sValid = r.shortTermValid && std::isfinite (r.samplePeak3sDb) && std::isfinite (r.rms3sDb);
        s.crest3sDb = s.crest3sValid ? (float) (r.samplePeak3sDb - r.rms3sDb) : 0.0f;
        s.crestIntegratedValid = peakAll > 0.0f && std::isfinite (r.rmsIntegratedDb);
        s.crestIntegratedDb = s.crestIntegratedValid ? toDb (peakAll) - (float) r.rmsIntegratedDb : 0.0f;

        s.overThresholdDb = std::min (0.0f, overThresholdDb.load (std::memory_order_relaxed));
        mailbox.publish();
    }
}
