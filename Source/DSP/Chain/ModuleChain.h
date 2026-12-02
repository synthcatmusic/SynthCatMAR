#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include "DelayLine.h"
#include "ProcessingModule.h"

namespace synthcat::dsp
{
    /** Ordered, bypassable, latency-compensated chain of ProcessingModules.

        Threading model
          * Configuration (addModule, set*Source) and prepare(): message thread, before audio runs.
          * requestOrder / restoreOrder / setModuleBypass / getters: message thread, any time.
            They communicate with the audio thread through single lock-free atomics.
          * process(): audio thread only. No allocation, no locks.

        Guarantees
          * Total latency = sum of module latencies. It does NOT depend on order or bypass state.
          * A bypassed module outputs its input delayed by its own latency (aligned dry path),
            so toggling bypass never shifts timing; transitions are 20 ms linear crossfades.
          * Order changes never produce silence or clicks: the chain crossfades (15 ms) to the
            latency-aligned original signal, swaps the order while that is the only audible
            signal, waits until every module has refilled its state, then crossfades back.
            The processed character is therefore briefly absent (~30 ms + latency), never muted.
          * Results are independent of the host block size (all events are sample-accurate
            relative to the start of the process() call that observes them). */
    class ModuleChain
    {
    public:
        static constexpr int    kMaxModules         = 16;     // order is packed 4 bits per slot in a uint64
        static constexpr int    kMaxChannels        = 2;
        static constexpr int    kMaxChunk           = 2048;
        static constexpr double kSmoothingSeconds   = 0.020;  // bypass / gain smoothing
        static constexpr double kRoutingFadeSeconds = 0.015;  // each half of a routing transition

        ModuleChain();
        ~ModuleChain();

        // ---- configuration (message thread, before prepare) ------------------------------
        /** Registers a module; returns its slot index. Default order = registration order with
            anchors applied. Returns -1 for invalid registrations (including after prepare),
            without changing the registered chain. Configuration calls still require quiescent audio. */
        int  addModule (ModuleInfo info, std::unique_ptr<ProcessingModule> module);

        /** Per-module bypass driven by an atomic (e.g. an APVTS raw parameter, >= 0.5 = bypassed). */
        void setBypassSource (const juce::String& moduleId, const std::atomic<float>* source);
        void setGlobalBypassSource (const std::atomic<float>* source) noexcept { globalBypassSource = source; }

        // ---- runtime control (message thread) ----------------------------------------------
        void setModuleBypass (const juce::String& moduleId, bool bypassed);
        void setGlobalBypass (bool bypassed) noexcept { globalBypassRequest.store (bypassed, std::memory_order_relaxed); }

        /** Strict: accepts only a complete, duplicate-free permutation that respects anchors.
            Returns false (and changes nothing) otherwise. */
        bool requestOrder (const juce::StringArray& moduleIds);

        /** Lenient, for state restore: repairs unknown / duplicate / missing ids and anchor
            violations deterministically, then requests the result. */
        void restoreOrder (const juce::StringArray& moduleIds);

        juce::StringArray sanitiseOrder (const juce::StringArray& moduleIds) const;
        juce::StringArray getRequestedOrder() const;
        juce::StringArray getActiveOrder() const;       // order currently being processed
        bool isTransitioning() const noexcept { return transitioning.load (std::memory_order_relaxed); }

        int  getNumModules() const noexcept { return (int) slots.size(); }
        ModuleInfo getModuleInfo (int slotIndex) const;
        int  findModule (const juce::String& moduleId) const noexcept;

        // ---- audio-thread API ---------------------------------------------------------------
        void prepare (double sampleRate, int numChannels);
        bool isPrepared() const noexcept { return prepared; }
        int  getLatencySamples() const noexcept { return globalLatency; }
        int  getRoutingFadeSamples() const noexcept { return fadeSamples; }
        int  getRoutingHoldSamples() const noexcept { return holdSamples; }

        // Auxiliary pointers (if present) reference numSamples read-only samples.
        // Both buses are captured before any in-place work on each segment.
        void process (float* const* channels, int numChannels, int numSamples,
                      SidechainHistory::Input external = {}) noexcept;

    private:
        struct Slot;
        enum class Phase { Idle, FadingOut, Holding, FadingIn };

        // order helpers
        static uint64_t encodeOrder (const std::vector<int>& order) noexcept;
        std::vector<int> decodeOrder (uint64_t code) const;
        std::vector<int> sanitiseToSlots (const juce::StringArray& ids) const;

        // audio thread
        void pollControls() noexcept;
        void processSegment (float* const* channels, int numChannels, int numSamples,
                             SidechainHistory::Input external) noexcept;
        void processSlot (Slot& slot, float* const* channels, int numChannels, int numSamples,
                          int precedingLatency) noexcept;
        void advancePhase (int numSamples) noexcept;
        void applyOrder (uint64_t code) noexcept;
        int  samplesUntilPhaseEvent() const noexcept;

        std::vector<std::unique_ptr<Slot>> slots;

        const std::atomic<float>* globalBypassSource = nullptr;
        std::atomic<bool> globalBypassRequest { false };
        juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> globalBypassMix;   // 0 = chain, 1 = dry

        juce::AudioBuffer<float> globalDry { kMaxChannels, kMaxChunk };
        DelayLine globalDelay;
        int globalLatency = 0;
        SidechainHistory sidechainHistory;
        bool captureSidechain = false;

        double sampleRate  = 0.0;
        int    numChannels = 2;
        bool   prepared    = false;

        // routing state machine (audio thread)
        std::array<int, kMaxModules> activeOrder {};
        int      numActive  = 0;
        uint64_t activeCode = 0;
        uint64_t pendingCode = 0;
        Phase    phase = Phase::Idle;
        float    transitionMix = 0.0f;        // 0 = chain, 1 = aligned dry
        int      phaseSamplesLeft = 0;
        int      fadeSamples = 1, holdSamples = 1;
        float    fadeStep = 1.0f;

        // message thread -> audio thread / UI mirrors
        std::atomic<uint64_t> requestedCode { 0 };
        std::atomic<uint64_t> activeCodeMirror { 0 };
        std::atomic<bool>     transitioning { false };
        static_assert (std::atomic<uint64_t>::is_always_lock_free, "order mailbox must be lock-free");

        std::array<float, kMaxChunk> mixRamp {}, weightRamp {};

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleChain)
    };
}
