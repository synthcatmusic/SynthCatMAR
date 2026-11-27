#pragma once

#include <array>
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>

#include "ModuleChain.h"
#include "ProcessingModule.h"

namespace synthcat::dsp
{
    /** Smoothed gain stage driven by a dB parameter. Used for the input and output stages.
        Steady state at 0 dB is a true no-op, so unity gain stays bit-exact. */
    class GainModule final : public ProcessingModule
    {
    public:
        explicit GainModule (const std::atomic<float>* gainDbSource) noexcept : source (gainDbSource) {}

        void prepare (double sampleRate, int /*maxBlockSize*/, int /*numChannels*/) override
        {
            smoother.reset (sampleRate, ModuleChain::kSmoothingSeconds);
            snapToParameter();
        }

        void reset() noexcept override { snapToParameter(); }

        void process (float* const* channels, int numChannels, int numSamples) noexcept override
        {
            smoother.setTargetValue (targetGain());

            if (! smoother.isSmoothing())
            {
                const float g = smoother.getTargetValue();
                if (! juce::exactlyEqual (g, 1.0f))
                    for (int c = 0; c < numChannels; ++c)
                        juce::FloatVectorOperations::multiply (channels[c], g, numSamples);
                return;
            }

            for (int i = 0; i < numSamples; ++i)
                ramp[(size_t) i] = smoother.getNextValue();

            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::multiply (channels[c], ramp.data(), numSamples);
        }

    private:
        float targetGain() const noexcept { return juce::Decibels::decibelsToGain (source->load (std::memory_order_relaxed)); }
        void snapToParameter() noexcept   { smoother.setCurrentAndTargetValue (targetGain()); }

        const std::atomic<float>* source;
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> smoother;
        std::array<float, ModuleChain::kMaxChunk> ramp {};
    };
}
