#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../../Parameters.h"
#include "../Chain/ProcessingModule.h"
#include "SaturationEngine.h"
#include "SaturationReferenceTable.h"

namespace synthcat::dsp
{
    // One instance owned by ModuleChain. Its external bypass is the chain's
    // latency-aligned crossfade, so the engine stays active and warm.
    class SaturationModule final : public ProcessingModule
    {
    public:
        explicit SaturationModule (juce::AudioProcessorValueTreeState& state, std::atomic<unsigned>& active) noexcept
            : activeFactor (active)
        {
            namespace id = synthcat::params::id;
            drive = state.getRawParameterValue (id::saturationDrive);
            mix = state.getRawParameterValue (id::saturationMix);
            character = state.getRawParameterValue (id::saturationCharacter);
            intensity = state.getRawParameterValue (id::saturationIntensity);
            output = state.getRawParameterValue (id::saturationOutput);
            model = state.getRawParameterValue (id::saturationModel);
            factor = state.getRawParameterValue (id::saturationFactor);
            autoGain = state.getRawParameterValue (id::saturationAutoGain);
        }

        void prepare (double sampleRate, int, int) override
        {
            rate = sampleRate;
            reset();
        }

        void reset() noexcept override
        {
            const auto p = targets();
            const auto m = selectedModel();
            const bool compensate = read (autoGain, 0) >= .5f;
            engine.prepare (rate, selectedFactor(), p, m, true,
                            compensate, compensate ? reference.gain (p, m) : 1.0);
            activeFactor.store (engine.activeFactor(), std::memory_order_release);
        }

        int getLatencySamples() const noexcept override { return static_cast<int> (SaturationEngine::latency); }

        void process (float* const* channels, int numChannels, int numSamples) noexcept override
        {
            if (numChannels <= 0 || numChannels > 2 || numSamples <= 0) return;
            const auto p = targets();
            const auto m = selectedModel();
            const bool compensate = read (autoGain, 0) >= .5f;
            engine.setTargets (p, m, true, compensate, compensate ? reference.gain (p, m) : 1.0);
            engine.requestFactor (selectedFactor());
            engine.process (channels, static_cast<unsigned> (numChannels), static_cast<unsigned> (numSamples));
            activeFactor.store (engine.activeFactor(), std::memory_order_release);
        }

    private:
        static float read (const std::atomic<float>* p, float fallback) noexcept
        {
            const float x = p == nullptr ? fallback : p->load (std::memory_order_relaxed);
            return std::isfinite (x) ? x : fallback;
        }
        SaturationTargets targets() const noexcept
        {
            return {read (drive, 0), read (mix, 100)/100.0, read (character, 0)/100.0,
                    read (intensity, 100)/100.0, read (output, 0)};
        }
        SaturationFactor selectedFactor() const noexcept
        {
            const auto v = read (factor, 0);
            return v >= 1.5f ? SaturationFactor::x8 : v >= .5f ? SaturationFactor::x4 : SaturationFactor::x2;
        }
        SaturationModel selectedModel() const noexcept
        {
            const auto v = std::clamp (read (model, 0), 0.0f, 3.0f);
            return static_cast<SaturationModel> (static_cast<unsigned> (v + .5f));
        }

        const std::atomic<float>* drive = nullptr;
        const std::atomic<float>* mix = nullptr;
        const std::atomic<float>* character = nullptr;
        const std::atomic<float>* intensity = nullptr;
        const std::atomic<float>* output = nullptr;
        const std::atomic<float>* model = nullptr;
        const std::atomic<float>* factor = nullptr;
        std::atomic<unsigned>& activeFactor;
        const std::atomic<float>* autoGain = nullptr;
        const SaturationReferenceTable& reference = saturationReferenceTable();
        SaturationEngine engine;
        double rate = 48000;
    };
}
