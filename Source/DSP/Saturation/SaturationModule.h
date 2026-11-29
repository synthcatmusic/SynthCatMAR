#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../../Parameters.h"
#include "../Chain/ProcessingModule.h"
#include "SaturationEngine.h"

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
        }

        void prepare (double sampleRate, int, int) override
        {
            rate = sampleRate;
            const auto v = read (factor, 0);
            selected = v >= 1.5f ? SaturationFactor::x8 : v >= .5f ? SaturationFactor::x4 : SaturationFactor::x2;
            reset();
            activeFactor.store (static_cast<unsigned> (selected), std::memory_order_release);
        }

        void reset() noexcept override
        {
            engine.prepare (rate, selected, targets(), selectedModel(), true);
        }

        int getLatencySamples() const noexcept override { return static_cast<int> (SaturationEngine::latency); }

        void process (float* const* channels, int numChannels, int numSamples) noexcept override
        {
            if (numChannels <= 0 || numChannels > 2 || numSamples <= 0) return;
            engine.setTargets (targets(), selectedModel(), true);
            engine.process (channels, static_cast<unsigned> (numChannels), static_cast<unsigned> (numSamples));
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
        SaturationEngine engine;
        SaturationFactor selected = SaturationFactor::x2;
        double rate = 48000;
    };
}
