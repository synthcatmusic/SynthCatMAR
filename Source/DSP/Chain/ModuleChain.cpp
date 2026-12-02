#include "ModuleChain.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace synthcat::dsp
{
    using Linear = juce::ValueSmoothingTypes::Linear;

    struct ModuleChain::Slot
    {
        ModuleInfo info;
        std::unique_ptr<ProcessingModule> module;
        const std::atomic<float>* bypassSource = nullptr;
        std::atomic<bool> bypassRequest { false };
        int latency = 0;
        bool sidechainConsumer = false;
        unsigned outputFlags = ProcessingModule::Wet;
        DelayLine dryDelay;
        juce::AudioBuffer<float> dry { kMaxChannels, kMaxChunk };
        juce::SmoothedValue<float, Linear> bypassMix;       // 0 = module, 1 = aligned dry

        bool isBypassRequested() const noexcept
        {
            return bypassSource != nullptr ? bypassSource->load (std::memory_order_relaxed) >= 0.5f
                                           : bypassRequest.load (std::memory_order_relaxed);
        }
    };

    namespace
    {
        void copyChannels (const float* const* src, float* const* dst, int numChannels, int n) noexcept
        {
            for (int c = 0; c < numChannels; ++c)
                juce::FloatVectorOperations::copy (dst[c], src[c], n);
        }

        // Returns `wet` weighted by wetWeight plus `dry` weighted by (1 - wetWeight).
        // The end points return one input untouched, so a NaN/Inf in the other path cannot
        // poison a fully weighted output (0 * NaN = NaN).
        inline float blend (float wet, float dry, float wetWeight) noexcept
        {
            if (wetWeight <= 0.0f) return dry;
            if (wetWeight >= 1.0f) return wet;
            return wet * wetWeight + dry * (1.0f - wetWeight);
        }
    }

    ModuleChain::ModuleChain()  = default;
    ModuleChain::~ModuleChain() = default;

    // ===================================================================== configuration
    int ModuleChain::addModule (ModuleInfo info, std::unique_ptr<ProcessingModule> module)
    {
        // A 17th module would overflow activeOrder and shift a uint64_t by 64 bits.
        // Reject malformed registrations in Release as well as Debug.
        if (prepared || module == nullptr || slots.size() >= static_cast<std::size_t> (kMaxModules)
            || info.id.isEmpty() || !info.id.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789_")
            || findModule (info.id) >= 0
            || (info.anchor != Anchor::None && info.anchor != Anchor::First && info.anchor != Anchor::Last))
            return -1;

        auto slot = std::make_unique<Slot>();
        slot->info   = std::move (info);
        slot->module = std::move (module);
        slots.push_back (std::move (slot));

        // Default order = registration order with anchors applied.
        juce::StringArray registration;
        for (auto& s : slots)
            registration.add (s->info.id);
        const auto code = encodeOrder (sanitiseToSlots (registration));
        requestedCode.store (code, std::memory_order_release);
        activeCodeMirror.store (code, std::memory_order_relaxed);
        activeCode = code;
        return (int) slots.size() - 1;
    }

    void ModuleChain::setBypassSource (const juce::String& moduleId, const std::atomic<float>* source)
    {
        const int i = findModule (moduleId);
        jassert (i >= 0);
        if (i >= 0)
            slots[(size_t) i]->bypassSource = source;
    }

    void ModuleChain::setModuleBypass (const juce::String& moduleId, bool bypassed)
    {
        const int i = findModule (moduleId);
        if (i >= 0 && slots[(size_t) i]->info.bypassable)
            slots[(size_t) i]->bypassRequest.store (bypassed, std::memory_order_relaxed);
    }

    int ModuleChain::findModule (const juce::String& moduleId) const noexcept
    {
        for (size_t i = 0; i < slots.size(); ++i)
            if (slots[i]->info.id == moduleId)
                return (int) i;
        return -1;
    }

    ModuleInfo ModuleChain::getModuleInfo (int slotIndex) const
    {
        return juce::isPositiveAndBelow (slotIndex, (int) slots.size()) ? slots[(size_t) slotIndex]->info : ModuleInfo {};
    }

    // ===================================================================== order handling
    uint64_t ModuleChain::encodeOrder (const std::vector<int>& order) noexcept
    {
        uint64_t code = 0;
        for (size_t i = 0; i < order.size() && i < (size_t) kMaxModules; ++i)
            code |= (uint64_t) (order[i] & 0xF) << (4 * i);
        return code;
    }

    std::vector<int> ModuleChain::decodeOrder (uint64_t code) const
    {
        std::vector<int> order;
        for (size_t i = 0; i < slots.size(); ++i)
            order.push_back ((int) ((code >> (4 * i)) & 0xF));
        return order;
    }

    std::vector<int> ModuleChain::sanitiseToSlots (const juce::StringArray& ids) const
    {
        std::vector<int> requested;
        std::vector<bool> seen (slots.size(), false);

        for (auto& id : ids)
        {
            const int i = findModule (id.trim());
            if (i >= 0 && ! seen[(size_t) i])
            {
                seen[(size_t) i] = true;
                requested.push_back (i);
            }
        }
        for (size_t i = 0; i < slots.size(); ++i)           // missing modules: registration order
            if (! seen[i])
                requested.push_back ((int) i);

        // Anchors: First-anchored modules lead, Last-anchored modules trail (registration order
        // within each anchor); free modules keep the requested relative order in the middle.
        std::vector<int> first, middle, last;
        for (size_t i = 0; i < slots.size(); ++i)
        {
            if (slots[i]->info.anchor == Anchor::First) first.push_back ((int) i);
            if (slots[i]->info.anchor == Anchor::Last)  last.push_back ((int) i);
        }
        for (int i : requested)
            if (slots[(size_t) i]->info.anchor == Anchor::None)
                middle.push_back (i);

        std::vector<int> result;
        result.insert (result.end(), first.begin(), first.end());
        result.insert (result.end(), middle.begin(), middle.end());
        result.insert (result.end(), last.begin(), last.end());
        return result;
    }

    juce::StringArray ModuleChain::sanitiseOrder (const juce::StringArray& ids) const
    {
        juce::StringArray out;
        for (int i : sanitiseToSlots (ids))
            out.add (slots[(size_t) i]->info.id);
        return out;
    }

    bool ModuleChain::requestOrder (const juce::StringArray& ids)
    {
        if (ids.size() != (int) slots.size())
            return false;

        const auto repaired = sanitiseOrder (ids);
        for (int i = 0; i < ids.size(); ++i)                // identical => already a valid permutation
            if (repaired[i] != ids[i])
                return false;

        requestedCode.store (encodeOrder (sanitiseToSlots (ids)), std::memory_order_release);
        return true;
    }

    void ModuleChain::restoreOrder (const juce::StringArray& ids)
    {
        requestedCode.store (encodeOrder (sanitiseToSlots (ids)), std::memory_order_release);
    }

    juce::StringArray ModuleChain::getRequestedOrder() const
    {
        juce::StringArray out;
        for (int i : decodeOrder (requestedCode.load (std::memory_order_acquire)))
            out.add (slots[(size_t) i]->info.id);
        return out;
    }

    juce::StringArray ModuleChain::getActiveOrder() const
    {
        juce::StringArray out;
        for (int i : decodeOrder (activeCodeMirror.load (std::memory_order_acquire)))
            out.add (slots[(size_t) i]->info.id);
        return out;
    }

    // ===================================================================== prepare
    void ModuleChain::prepare (double sr, int channels)
    {
        sampleRate  = sr;
        numChannels = juce::jlimit (1, kMaxChannels, channels);
        globalLatency = 0;
        bool hasSidechainConsumer = false;

        for (auto& sp : slots)
        {
            Slot& s = *sp;
            s.module->prepare (sr, kMaxChunk, numChannels);
            s.module->reset();
            s.latency = juce::jmax (0, s.module->getLatencySamples());
            globalLatency += s.latency;
            s.sidechainConsumer = s.module->usesSidechain();
            hasSidechainConsumer = hasSidechainConsumer || s.sidechainConsumer;

            s.dry.setSize (kMaxChannels, kMaxChunk);
            s.dry.clear();
            s.dryDelay.prepare (numChannels, s.latency);
            s.bypassMix.reset (sr, kSmoothingSeconds);
            s.bypassMix.setCurrentAndTargetValue (s.info.bypassable && s.isBypassRequested() ? 1.0f : 0.0f);
        }

        static_assert (kMaxChunk <= SidechainHistory::maxChunk);
        // No capture work or history allocation for the existing non-consuming chain.
        captureSidechain = sidechainHistory.prepare (hasSidechainConsumer ? globalLatency : 0,
                                                      hasSidechainConsumer ? kMaxChunk : 0);

        globalDry.setSize (kMaxChannels, kMaxChunk);
        globalDry.clear();
        globalDelay.prepare (numChannels, globalLatency);

        const bool gb = globalBypassSource != nullptr ? globalBypassSource->load() >= 0.5f
                                                      : globalBypassRequest.load();
        globalBypassMix.reset (sr, kSmoothingSeconds);
        globalBypassMix.setCurrentAndTargetValue (gb ? 1.0f : 0.0f);

        fadeSamples = juce::jmax (1, juce::roundToInt (kRoutingFadeSeconds * sr));
        fadeStep    = 1.0f / (float) fadeSamples;
        holdSamples = globalLatency + juce::jmax (16, juce::roundToInt (0.002 * sr));

        applyOrder (requestedCode.load (std::memory_order_acquire));   // adopt requested order, no transition
        pendingCode = activeCode;
        phase = Phase::Idle;
        transitionMix = 0.0f;
        phaseSamplesLeft = 0;
        transitioning.store (false, std::memory_order_relaxed);
        prepared = true;
    }

    // ===================================================================== audio thread
    void ModuleChain::applyOrder (uint64_t code) noexcept
    {
        numActive = (int) slots.size();
        for (int i = 0; i < numActive; ++i)
            activeOrder[(size_t) i] = (int) ((code >> (4 * i)) & 0xF);

        activeCode = code;
        activeCodeMirror.store (code, std::memory_order_release);

        // Modules now see a different input: restart every module and dry delay from a clean state.
        // This happens while only the aligned dry signal is audible.
        for (auto& sp : slots)
        {
            sp->module->reset();
            sp->dryDelay.reset();
        }
    }

    void ModuleChain::pollControls() noexcept
    {
        const bool gb = globalBypassSource != nullptr ? globalBypassSource->load (std::memory_order_relaxed) >= 0.5f
                                                      : globalBypassRequest.load (std::memory_order_relaxed);
        globalBypassMix.setTargetValue (gb ? 1.0f : 0.0f);

        for (auto& sp : slots)
            if (sp->info.bypassable)
                sp->bypassMix.setTargetValue (sp->isBypassRequested() ? 1.0f : 0.0f);

        pendingCode = requestedCode.load (std::memory_order_acquire);

        if (pendingCode != activeCode)
        {
            if (phase == Phase::Idle)
            {
                phase = Phase::FadingOut;
                phaseSamplesLeft = fadeSamples;
            }
            else if (phase == Phase::FadingIn)              // retarget from wherever the fade-in has got to
            {
                phase = Phase::FadingOut;
                phaseSamplesLeft = juce::jmax (1, (int) std::ceil ((1.0f - transitionMix) * (float) fadeSamples));
            }
        }
    }

    int ModuleChain::samplesUntilPhaseEvent() const noexcept
    {
        return phase == Phase::Idle ? INT_MAX : juce::jmax (1, phaseSamplesLeft);
    }

    void ModuleChain::advancePhase (int n) noexcept
    {
        switch (phase)
        {
            case Phase::Idle:
                break;

            case Phase::FadingOut:
                transitionMix = juce::jmin (1.0f, transitionMix + fadeStep * (float) n);
                if ((phaseSamplesLeft -= n) <= 0)
                {
                    transitionMix = 1.0f;
                    if (pendingCode != activeCode)
                    {
                        applyOrder (pendingCode);
                        phase = Phase::Holding;
                        phaseSamplesLeft = holdSamples;
                    }
                    else
                    {
                        phase = Phase::FadingIn;
                        phaseSamplesLeft = fadeSamples;
                    }
                }
                break;

            case Phase::Holding:
                if ((phaseSamplesLeft -= n) <= 0)
                {
                    if (pendingCode != activeCode)          // a newer request arrived meanwhile
                    {
                        applyOrder (pendingCode);
                        phaseSamplesLeft = holdSamples;
                    }
                    else
                    {
                        phase = Phase::FadingIn;
                        phaseSamplesLeft = fadeSamples;
                    }
                }
                break;

            case Phase::FadingIn:
                transitionMix = juce::jmax (0.0f, transitionMix - fadeStep * (float) n);
                if ((phaseSamplesLeft -= n) <= 0)
                {
                    transitionMix = 0.0f;
                    phase = Phase::Idle;
                    if (pendingCode != activeCode)
                    {
                        phase = Phase::FadingOut;
                        phaseSamplesLeft = fadeSamples;
                    }
                }
                break;
        }
    }

    void ModuleChain::process (float* const* channels, int channelCount, int totalSamples,
                               SidechainHistory::Input external) noexcept
    {
        if (! prepared || totalSamples <= 0)
            return;

        const int nCh = juce::jmin (channelCount, numChannels);
        if (nCh <= 0)
            return;

        pollControls();

        int pos = 0;
        while (pos < totalSamples)
        {
            const int n = std::min ({ totalSamples - pos, kMaxChunk, samplesUntilPhaseEvent() });

            float* ptrs[kMaxChannels] {};
            for (int c = 0; c < nCh; ++c)
                ptrs[c] = channels[c] + pos;

            // Capture before the ramps advance. A segment containing any
            // bypass/routing mix is deliberately not labelled fully wet.
            unsigned flags = 0;
            if (globalBypassMix.isSmoothing() || globalBypassMix.getTargetValue() > 0.0f)
                flags |= ProcessingModule::GlobalBypass;
            if (phase != Phase::Idle) flags |= ProcessingModule::RoutingTransition;
            const SidechainHistory::Input aux { external.left ? external.left + pos : nullptr,
                                                 external.right ? external.right + pos : nullptr };
            processSegment (ptrs, nCh, n, aux);
            if (numActive > 0)
            {
                auto& last = *slots[(size_t) activeOrder[(size_t) (numActive-1)]];
                last.module->observeMasterOutput(ptrs,nCh,n,flags | last.outputFlags);
            }
            advancePhase (n);
            pos += n;
        }

        transitioning.store (phase != Phase::Idle, std::memory_order_relaxed);
    }

    void ModuleChain::processSlot (Slot& s, float* const* ch, int nCh, int n, int precedingLatency) noexcept
    {
        const auto processWet = [&]() noexcept
        {
            if (s.sidechainConsumer)
            {
                const SidechainContext context (sidechainHistory, precedingLatency);
                s.module->processWithSidechain (ch, nCh, n, context);
            }
            else
                s.module->process (ch, nCh, n);
        };
        if (! s.info.bypassable)
        {
            s.outputFlags = ProcessingModule::Wet;
            processWet();
            return;
        }

        const bool smoothing    = s.bypassMix.isSmoothing();
        const bool targetBypass = s.bypassMix.getTargetValue() >= 0.5f;
        const bool steadyActive = ! smoothing && ! targetBypass;
        s.outputFlags = smoothing ? ProcessingModule::LocalTransition
                                  : targetBypass ? ProcessingModule::LocalBypass : ProcessingModule::Wet;

        float* const* dry = s.dry.getArrayOfWritePointers();

        // The aligned dry path exists only when needed, except that a latent module's delay line
        // must always be fed so that its history is valid the moment bypass engages.
        if (! steadyActive || s.latency > 0)
        {
            copyChannels (ch, dry, nCh, n);
            if (s.latency > 0)
                s.dryDelay.process (dry, nCh, n);
        }

        processWet();                                      // warm bypass: always processed

        if (steadyActive)
            return;

        s.module->processAlignedDry(dry,nCh,n);
        if (! smoothing)                                    // fully bypassed
        {
            copyChannels (dry, ch, nCh, n);
            return;
        }

        for (int i = 0; i < n; ++i)
            mixRamp[(size_t) i] = s.bypassMix.getNextValue();

        for (int c = 0; c < nCh; ++c)
            for (int i = 0; i < n; ++i)
                ch[c][i] = blend (dry[c][i], ch[c][i], mixRamp[(size_t) i]);   // weight of the dry path
    }

    void ModuleChain::processSegment (float* const* ch, int nCh, int n,
                                      SidechainHistory::Input external) noexcept
    {
        // Keep history continuous through routing transitions. Only the module
        // states/dry delays reset on applyOrder; the source timeline does not.
        if (captureSidechain)
            sidechainHistory.capture ({ ch[0], nCh == 2 ? ch[1] : nullptr }, external, n);
        const bool bSmoothing = globalBypassMix.isSmoothing();
        const bool tRamping   = phase == Phase::FadingOut || phase == Phase::FadingIn;
        const float bConst    = globalBypassMix.getTargetValue();
        const float tConst    = phase == Phase::Holding ? 1.0f : 0.0f;
        const bool  fullyWet  = ! bSmoothing && ! tRamping && bConst <= 0.0f && tConst <= 0.0f;

        float* const* gdry = globalDry.getArrayOfWritePointers();

        if (globalLatency > 0 || ! fullyWet)
        {
            copyChannels (ch, gdry, nCh, n);
            if (globalLatency > 0)
                globalDelay.process (gdry, nCh, n);         // aligned with the chain's total latency
        }

        int precedingLatency = 0;
        for (int p = 0; p < numActive; ++p)
        {
            auto& slot = *slots[(size_t) activeOrder[(size_t) p]];
            processSlot (slot, ch, nCh, n, precedingLatency);
            precedingLatency += slot.latency;
        }

        if (fullyWet)
            return;

        if (! bSmoothing && ! tRamping)                     // constant weights
        {
            const float wetWeight = (1.0f - bConst) * (1.0f - tConst);
            if (wetWeight <= 0.0f)
            {
                copyChannels (gdry, ch, nCh, n);
                return;
            }
            for (int c = 0; c < nCh; ++c)
                for (int i = 0; i < n; ++i)
                    ch[c][i] = blend (ch[c][i], gdry[c][i], wetWeight);
            return;
        }

        const float dir = phase == Phase::FadingOut ? 1.0f : -1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float b = bSmoothing ? globalBypassMix.getNextValue() : bConst;
            const float t = tRamping ? juce::jlimit (0.0f, 1.0f, transitionMix + dir * fadeStep * (float) i) : tConst;
            weightRamp[(size_t) i] = (1.0f - b) * (1.0f - t);
        }

        for (int c = 0; c < nCh; ++c)
            for (int i = 0; i < n; ++i)
                ch[c][i] = blend (ch[c][i], gdry[c][i], weightRamp[(size_t) i]);
    }
}
