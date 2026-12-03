#pragma once

#include <juce_core/juce_core.h>
#include "../Sidechain/SidechainHistory.h"

namespace synthcat::dsp
{
    /** Where a module may sit in the chain.
        First / Last modules are anchored: they always occupy the start / end of the chain
        and cannot be reordered by the user (e.g. input gain, true-peak limiter, output gain).
        If several modules share an anchor they keep their registration order. */
    enum class Anchor { None, First, Last };

    struct ModuleInfo
    {
        /** Stable identifier. [a-z0-9_]+ only. Saved in presets and host state: NEVER rename. */
        juce::String id;
        juce::String displayName;
        Anchor anchor = Anchor::None;
        /** If false the chain never bypasses this module (e.g. the gain stages). */
        bool bypassable = true;
    };

    /** Read-only, segment-local detector view. Only valid during processWithSidechain;
        never retain it or its history reference. Delay is the sum of reported latencies
        of preceding slots in the ACTIVE order, including bypassed modules. */
    class SidechainContext final
    {
    public:
        SidechainContext (const SidechainHistory& h, int delay) noexcept : history (h), preceding (delay) {}
        int precedingLatencySamples() const noexcept { return preceding; }
        SidechainHistory::Sample read (SidechainHistory::Source source, int offset) const noexcept
        { return history.read (source, preceding, offset); }
        // Serial internal stages may need their fixed prefix too.
        SidechainHistory::Sample readWithAdditionalLatency (SidechainHistory::Source source, int offset,
                                                            unsigned extra) const noexcept
        {
            if (preceding < 0 || preceding > SidechainHistory::maxDelay
                || extra > static_cast<unsigned>(SidechainHistory::maxDelay - preceding)) return {};
            return history.read (source, preceding + static_cast<int>(extra), offset);
        }
    private:
        const SidechainHistory& history;
        const int preceding;
    };

    /** A real-time DSP unit that processes audio in place.

        Contract (enforced by ModuleChain, relied upon by every module):
          - prepare() runs on the message thread and may allocate. After it returns,
            getLatencySamples() must stay constant until the next prepare().
          - process()/reset() run on the audio thread: no allocation, no locks, no I/O.
          - process() receives at most ModuleChain::kMaxChunk samples per call and must give
            identical results regardless of how a stream is split into calls.
          - The module must tolerate being processed while bypassed ("warm bypass"): the chain
            keeps feeding it so that un-bypassing never starts from a cold state. */
    class ProcessingModule
    {
    public:
        virtual ~ProcessingModule() = default;

        virtual void prepare (double sampleRate, int maxBlockSize, int numChannels) = 0;
        virtual void reset() noexcept = 0;
        virtual void process (float* const* channels, int numChannels, int numSamples) noexcept = 0;
        virtual int  getLatencySamples() const noexcept { return 0; }

        // Fixed capability, queried at prepare. Opt-in modules may select local
        // input directly or read PRE/EXTERNAL through this context. Existing
        // modules keep the original process() path, including the limiter.
        virtual bool usesSidechain() const noexcept { return false; }
        virtual void processWithSidechain (float* const* channels, int numChannels, int numSamples,
                                           const SidechainContext&) noexcept
        { process (channels, numChannels, numSamples); }

        // Opt-in final-stage observation. Status describes the entire segment
        // conservatively, including any bypass/routing transition.
        enum OutputFlags : unsigned
        {
            Wet=1u, LocalBypass=2u, LocalTransition=4u, GlobalBypass=8u,
            RoutingTransition=16u, Unavailable=32u, Settling=64u
        };
        // Called after process() only on the already latency-aligned local
        // dry buffer when it will be used. Ordinary modules leave it unchanged.
        virtual void processAlignedDry(float* const*,int,int) noexcept {}
        // Called on the last slot after local/global/routing mixing. Read-only,
        // before any processor monitor audition. No pointers retained.
        virtual void observeMasterOutput(const float* const*,int,int,unsigned) noexcept {}
    };
}
