#pragma once
#include "SaturationOversampling.h"
#include "SaturationControls.h"
#include "SaturationCompensation.h"
#include <limits>

namespace synthcat::dsp
{
    // Fixed-latency composite core. All methods are audio-thread owned after prepare.
    // One instance per stereo/mono stream; no host parameter or thread publication here.
    class SaturationEngine final
    {
    public:
        static constexpr unsigned latency = 112;
        void prepare (double sampleRate, SaturationFactor factor, SaturationTargets targets = {},
                      SaturationModel model = SaturationModel::Tube, bool enabled = false,
                      bool compensate = false, double initialGain = 1.0) noexcept
        {
            rate = compensationRate (sampleRate);
            selection = factor == SaturationFactor::x8 ? 2u : factor == SaturationFactor::x4 ? 1u : 0u;
            requestedSelection = selection;
            factorPhase = FactorPhase::idle;
            factorWet = 1.0; factorRemaining = 0;
            controls.prepare (rate, targets);
            compensation.prepare (rate, compensate, initialGain);
            rampLength = static_cast<unsigned> (std::ceil (.02 * rate));
            modelCurrent.fill (0); modelCurrent[index (model)] = 1;
            modelTarget = modelCurrent; modelStep.fill (0); modelRemaining = 0;
            active = activeTarget = enabled ? 1.0 : 0.0; activeStep = 0; activeRemaining = 0;
            for (auto& ch : channels)
            {
                ch.x2.reset(); ch.x4.reset(); ch.x8.reset(); ch.dc.prepare (rate);
                ch.dry = {}; ch.pad = {};
            }
        }

        // Audio-thread only. Requests coalesce; selection changes only while the
        // factor transition is entirely on the latency-aligned dry path.
        void requestFactor (SaturationFactor factor) noexcept
        {
            requestedSelection = factor == SaturationFactor::x8 ? 2u : factor == SaturationFactor::x4 ? 1u : 0u;
            if (requestedSelection != selection && factorPhase == FactorPhase::idle)
            {
                factorPhase = FactorPhase::fadeOut;
                factorRemaining = rampLength;
            }
        }
        unsigned activeFactor() const noexcept { return 2u << selection; }
        bool factorTransitioning() const noexcept { return factorPhase != FactorPhase::idle; }

        // Model and enable can also change live.
        void setTargets (SaturationTargets targets, SaturationModel model, bool enabled,
                         bool compensate = false, double precomputedGain = 1.0) noexcept
        {
            controls.setTargets (targets);
            compensation.setTarget (compensate, precomputedGain);
            std::array<double, 4> next {}; next[index (model)] = 1;
            if (next != modelTarget)
            {
                modelTarget = next; modelRemaining = rampLength;
                for (unsigned i = 0; i < 4; ++i) modelStep[i] = (next[i] - modelCurrent[i])/rampLength;
            }
            const double want = enabled ? 1.0 : 0.0;
            if (want != activeTarget)
            {
                activeTarget = want; activeRemaining = rampLength;
                activeStep = (want-active)/rampLength;
            }
        }

        void process (float* const* audio, unsigned count, unsigned samples) noexcept
        {
            if (audio == nullptr || count == 0 || count > 2) return;
            for (unsigned c = 0; c < count; ++c) if (audio[c] == nullptr) return;
            for (unsigned i = 0; i < samples; ++i)
            {
                advanceFactor();
                const auto p = controls.advance();
                const double gain = compensation.advance();
                if (modelRemaining != 0)
                {
                    if (--modelRemaining == 0) modelCurrent = modelTarget;
                    else for (unsigned m = 0; m < 4; ++m) modelCurrent[m] += modelStep[m];
                }
                if (activeRemaining != 0)
                {
                    if (--activeRemaining == 0) active = activeTarget;
                    else active += activeStep;
                }
                const auto shape = [&](double x) noexcept
                {
                    double y = 0;
                    for (unsigned m = 0; m < 4; ++m)
                        if (modelCurrent[m] > 0) y += modelCurrent[m] * controlledWet (x, static_cast<SaturationModel> (m), p);
                    return y;
                };
                for (unsigned c = 0; c < count; ++c)
                {
                    auto& ch = channels[c];
                    const float x = audio[c][i];
                    // Preserve all finite dry samples, including values outside the wet clamp.
                    const float dry = ch.dry.push (std::isfinite (x) ? x : 0.0f, latency);
                    auto& os = selection == 2 ? ch.x8 : selection == 1 ? ch.x4 : ch.x2;
                    const double filtered = os.processShapedSample (x, shape);
                    const double wet = ch.dc.process (ch.pad.push (filtered, latency-os.latencySamples()));
                    const double mixed = controlledMix (dry, gain*wet, p);
                    // Preserve output gain and the user mix while fading the
                    // wet contribution to aligned dry. The DC blocker is shared
                    // across factors; it is not reset during a factor change.
                    const double linear = p.output * static_cast<double> (dry);
                    const double transitioned = factorWet == 1 ? mixed : factorWet == 0 ? linear
                        : (1-factorWet)*linear + factorWet*mixed;
                    // Endpoints are explicit: subtracting a huge dry value from a
                    // small wet value can erase the latter even in double precision.
                    if (active == 0) audio[c][i] = dry;
                    else
                    {
                        const double result = active == 1 ? transitioned : (1-active)*dry + active*transitioned;
                        constexpr double limit = static_cast<double> (std::numeric_limits<float>::max());
                        audio[c][i] = static_cast<float> (std::clamp (result, -limit, limit));
                    }
                }
            }
        }

    private:
        enum class FactorPhase { idle, fadeOut, warm, fadeIn };

        void advanceFactor() noexcept
        {
            if (factorPhase == FactorPhase::idle) return;
            if (factorPhase == FactorPhase::fadeOut)
            {
                factorWet = static_cast<double> (--factorRemaining)/rampLength;
                if (factorRemaining == 0)
                {
                    if (selection != requestedSelection)
                    {
                        selection = requestedSelection;
                        for (auto& ch : channels)
                        {
                            auto& os = selection == 2 ? ch.x8 : selection == 1 ? ch.x4 : ch.x2;
                            os.reset();
                            ch.pad = {};
                        }
                    }
                    // Maximum FIR round-trip support is 224 base samples;
                    // include extra margin before exposing the new wet path.
                    factorRemaining = 256;
                    factorPhase = FactorPhase::warm;
                }
            }
            else if (factorPhase == FactorPhase::warm)
            {
                if (--factorRemaining == 0)
                {
                    // If the request changed during warm-up, restart the
                    // bounded transition at the next fade boundary.
                    factorRemaining = rampLength;
                    factorPhase = FactorPhase::fadeIn;
                }
            }
            else
            {
                factorWet = 1.0-static_cast<double> (--factorRemaining)/rampLength;
                if (factorRemaining == 0)
                {
                    factorWet = 1.0;
                    factorPhase = FactorPhase::idle;
                    if (selection != requestedSelection)
                    {
                        factorPhase = FactorPhase::fadeOut;
                        factorRemaining = rampLength;
                    }
                }
            }
        }

        static unsigned index (SaturationModel model) noexcept
        {
            const auto v = static_cast<unsigned> (model); return v < 4 ? v : 0;
        }
        template<class T> struct Delay
        {
            std::array<T, 128> data {}; unsigned head = 0;
            T push (T x, unsigned delay) noexcept
            {
                data[head] = x;
                const T y = data[(head-delay)&127u];
                head = (head+1u)&127u; return y;
            }
        };
        struct Channel
        {
            SaturationOversampling x2 {SaturationFactor::x2}, x4 {SaturationFactor::x4}, x8 {SaturationFactor::x8};
            SaturationDcBlocker dc;
            Delay<float> dry;
            Delay<double> pad;
        };
        std::array<Channel, 2> channels {};
        SaturationControls controls;
        SaturationGainCompensation compensation;
        std::array<double,4> modelCurrent {1,0,0,0}, modelTarget {1,0,0,0}, modelStep {};
        unsigned modelRemaining = 0, activeRemaining = 0, rampLength = 960, selection = 0;
        unsigned requestedSelection = 0, factorRemaining = 0;
        FactorPhase factorPhase = FactorPhase::idle;
        double factorWet = 1.0;
        double active = 0, activeTarget = 0, activeStep = 0, rate = 48000;
    };
}
