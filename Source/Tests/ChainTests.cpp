#include <memory>
#include <juce_audio_basics/juce_audio_basics.h>

#include "AllocationTracker.h"
#include "DSP/Chain/ModuleChain.h"
#include "SynthCatTest.h"
#include "TestModules.h"
#include "TestUtils.h"

namespace
{
    using namespace synthcat;
    using namespace synthcat::test;
    using dsp::Anchor;
    using dsp::ModuleChain;

    constexpr double kRates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };

    struct ChainRig
    {
        ModuleChain chain;
        double sr;
        int channels;

        explicit ChainRig (double sampleRate = 48000.0, int numChannels = 2) : sr (sampleRate), channels (numChannels) {}

        void add (const char* id, std::unique_ptr<dsp::ProcessingModule> m, Anchor a = Anchor::None, bool bypassable = true)
        {
            chain.addModule ({ id, id, a, bypassable }, std::move (m));
        }

        void prepare() { chain.prepare (sr, channels); }

        void run (juce::AudioBuffer<float>& buf, int start, int num, int block)
        {
            for (int pos = 0; pos < num; pos += block)
            {
                const int n = juce::jmin (block, num - pos);
                float* ptrs[2] {};
                for (int c = 0; c < buf.getNumChannels(); ++c)
                    ptrs[c] = buf.getWritePointer (c, start + pos);
                chain.process (ptrs, buf.getNumChannels(), n);
            }
        }
    };

    template <typename T, typename... Args>
    std::unique_ptr<dsp::ProcessingModule> make (Args&&... args)
    {
        return std::make_unique<T> (std::forward<Args> (args)...);
    }
}

class ChainTests final : public synthcat::test::SynthCatTest
{
public:
    ChainTests() : SynthCatTest ("Phase 2: module chain") {}

    void runTest() override
    {
        testRegistrationGuards();
        testEmptyChainPassThrough();
        testOrderChangesResult();
        testAnchorsAndInvalidOrders();
        testLatencyIsSumAndConstant();
        testBypassKeepsAlignment();
        testBypassIsClickFreeAndWarm();
        testReorderNeverDropsOut();
        testReorderWithLatencyMatchesGolden();
        testRapidReorderRequests();
        testBlockSizeIndependence();
        testAlignmentAtAllSampleRatesAndChannelCounts();
        testResetAndWarmCounters();
        testNoAllocationDuringTransitions();
        testSoak();
    }

private:
    // ------------------------------------------------------------------------------------------
    void testRegistrationGuards()
    {
        begin ("Module registration rejects invalid inputs in Release and Debug");
        ModuleChain chain;
        expectEquals (chain.addModule ({ "", "empty", Anchor::None, true }, make<ScaleModule> (1.0f)), -1);
        expectEquals (chain.addModule ({ "bad-id", "bad", Anchor::None, true }, make<ScaleModule> (1.0f)), -1);
        expectEquals (chain.addModule ({ "null", "null", Anchor::None, true }, nullptr), -1);
        expectEquals (chain.addModule ({ "anchor", "anchor", static_cast<Anchor> (99), true }, make<ScaleModule> (1.0f)), -1);
        for (int i = 0; i < ModuleChain::kMaxModules; ++i)
        {
            const auto id = "m" + juce::String (i);
            expectEquals (chain.addModule ({ id, id, Anchor::None, true }, make<ScaleModule> (1.0f)), i);
        }
        const auto order = chain.getRequestedOrder();
        expectEquals (chain.addModule ({ "overflow", "overflow", Anchor::None, true }, make<ScaleModule> (1.0f)), -1);
        expectEquals (chain.getNumModules(), ModuleChain::kMaxModules);
        expect (chain.getRequestedOrder() == order);
        chain.prepare (48000, 2);
        expectEquals (chain.addModule ({ "late", "late", Anchor::None, true }, make<ScaleModule> (1.0f)), -1);
        auto audio = dc (2, 128, 0.25f);
        chain.process (audio.getArrayOfWritePointers(), 2, 128);
        expectEquals (audio.getSample (0, 127), 0.25f);
        expect (chain.getActiveOrder() == order);
        ModuleChain spare;
        expectEquals (spare.addModule ({ "dup", "dup", Anchor::None, true }, make<ScaleModule> (1.0f)), 0);
        expectEquals (spare.addModule ({ "dup", "dup", Anchor::None, true }, make<ScaleModule> (1.0f)), -1);
        spare.prepare (48000, 2);
        expectEquals (spare.addModule ({ "late", "late", Anchor::None, true }, make<ScaleModule> (1.0f)), -1);
        expectEquals (spare.getNumModules(), 1);
    }

    void testEmptyChainPassThrough()
    {
        begin ("Empty chain is a bit-exact pass-through (global bypass on and off)");
        for (double sr : kRates)
            for (int ch : { 1, 2 })
            {
                ChainRig r (sr, ch);
                r.prepare();
                const auto in = sine (ch, (int) (sr * 0.2), sr, 997.0, 0.5f);

                auto out = in;
                r.run (out, 0, out.getNumSamples(), 512);
                expectEquals (maxAbsDiff (in, out), 0.0f, "active, sr=" + juce::String (sr));

                // Bypass crossfades two identical signals: during the 20 ms ramp the blend may differ from
                // the input by one rounding step; once settled the output must be bit-exact again.
                r.chain.setGlobalBypass (true);
                out = in;
                r.run (out, 0, out.getNumSamples(), 512);
                expect (maxAbsDiff (in, out) < 1.0e-6f, "bypass ramp, sr=" + juce::String (sr));
                expectEquals (maxAbsDiff (in, out, (int) (sr * 0.1)), 0.0f, "bypassed and settled, sr=" + juce::String (sr));
            }
    }

    void testOrderChangesResult()
    {
        begin ("Order is honoured: non-commutative modules give different results");
        ChainRig r;
        r.add ("scale",  make<ScaleModule> (2.0f));
        r.add ("offset", make<OffsetModule> (0.1f));
        r.prepare();

        expect (r.chain.getActiveOrder() == juce::StringArray { "scale", "offset" }, "default order is registration order");

        auto buf = dc (2, 20000, 0.25f);
        r.run (buf, 0, 9600, 480);
        expectWithinAbsoluteError (buf.getSample (0, 9599), 0.25f * 2.0f + 0.1f, 1.0e-6f);        // scale -> offset

        expect (r.chain.requestOrder ({ "offset", "scale" }));
        r.run (buf, 9600, 10400, 480);
        expectWithinAbsoluteError (buf.getSample (0, 19999), (0.25f + 0.1f) * 2.0f, 1.0e-6f);     // offset -> scale
        expect (r.chain.getActiveOrder() == juce::StringArray { "offset", "scale" });
        expect (! r.chain.isTransitioning());
    }

    void testAnchorsAndInvalidOrders()
    {
        begin ("Anchors are enforced and invalid order requests are rejected");
        ChainRig r;
        r.add ("in",  make<ScaleModule> (1.0f), Anchor::First, false);
        r.add ("a",   make<ScaleModule> (1.0f));
        r.add ("b",   make<ScaleModule> (1.0f));
        r.add ("out", make<ScaleModule> (1.0f), Anchor::Last, false);

        expect (r.chain.getRequestedOrder() == juce::StringArray { "in", "a", "b", "out" });
        expect (r.chain.requestOrder ({ "in", "b", "a", "out" }));
        expect (! r.chain.requestOrder ({ "a", "in", "b", "out" }), "first anchor moved");
        expect (r.chain.requestOrder ({ "in", "a", "b", "out" }), "a valid permutation is accepted");
        expect (r.chain.requestOrder ({ "in", "b", "a", "out" }));
        expect (! r.chain.requestOrder ({ "in", "b", "out", "a" }), "last anchor moved");
        expect (! r.chain.requestOrder ({ "in", "a", "a", "out" }), "duplicate id");
        expect (! r.chain.requestOrder ({ "in", "a", "zzz", "out" }), "unknown id");
        expect (! r.chain.requestOrder ({ "in", "a", "out" }), "missing id");
        expect (r.chain.getRequestedOrder() == juce::StringArray { "in", "b", "a", "out" }, "rejected requests must change nothing");

        expect (r.chain.sanitiseOrder ({ "b", "zzz", "b", "out", "in" }) == juce::StringArray { "in", "b", "a", "out" });
        r.chain.restoreOrder ({ "zzz" });
        expect (r.chain.getRequestedOrder() == juce::StringArray { "in", "a", "b", "out" }, "lenient restore repairs to default");
    }

    // ------------------------------------------------------------------------------------------
    // Runs `warmup` zeros, an impulse at `at`, and checks it re-appears exactly at at+expectedLatency.
    void expectImpulseAt (ChainRig& r, int expectedLatency, float expectedValue, const juce::String& label)
    {
        const int at = 3000, total = 6000;
        auto buf = impulse (r.channels, total, at);
        r.run (buf, 0, total, 480);
        for (int ch = 0; ch < r.channels; ++ch)
        {
            expectEquals (peakIndex (buf, ch), at + expectedLatency, label + " (peak position)");
            expectWithinAbsoluteError (buf.getSample (ch, at + expectedLatency), expectedValue, 1.0e-6f, label);
            expect (maxAbsOutside (buf, ch, at + expectedLatency, at + expectedLatency) < 1.0e-6f, label + " (nothing else)");
        }
    }

    void testLatencyIsSumAndConstant()
    {
        begin ("Total latency is the sum of module latencies and never changes with bypass or order");
        ChainRig r;
        r.add ("d1", make<DelayScaleModule> (64, 1.0f));
        r.add ("d2", make<DelayScaleModule> (32, 1.0f));
        r.prepare();
        expectEquals (r.chain.getLatencySamples(), 96);

        expectImpulseAt (r, 96, 1.0f, "both active");

        r.chain.setModuleBypass ("d1", true);
        expectImpulseAt (r, 96, 1.0f, "d1 bypassed");

        r.chain.setModuleBypass ("d1", false);
        r.chain.setModuleBypass ("d2", true);
        expectImpulseAt (r, 96, 1.0f, "d2 bypassed");

        r.chain.setModuleBypass ("d1", true);
        expectImpulseAt (r, 96, 1.0f, "both bypassed");

        r.chain.setModuleBypass ("d1", false);
        r.chain.setModuleBypass ("d2", false);
        expect (r.chain.requestOrder ({ "d2", "d1" }));
        expectImpulseAt (r, 96, 1.0f, "reordered");

        r.chain.setGlobalBypass (true);
        expectImpulseAt (r, 96, 1.0f, "global bypass (aligned dry path)");
        expectEquals (r.chain.getLatencySamples(), 96);
    }

    void testBypassKeepsAlignment()
    {
        begin ("A bypassed module outputs its input delayed by its own latency");
        for (int ch : { 1, 2 })
        {
            ChainRig r (48000.0, ch);
            r.add ("half", make<DelayScaleModule> (64, 0.5f));
            r.prepare();
            expectEquals (r.chain.getLatencySamples(), 64);

            expectImpulseAt (r, 64, 0.5f, "active, ch=" + juce::String (ch));
            r.chain.setModuleBypass ("half", true);
            expectImpulseAt (r, 64, 1.0f, "bypassed, ch=" + juce::String (ch));       // unprocessed but time-aligned
            r.chain.setModuleBypass ("half", false);
            expectImpulseAt (r, 64, 0.5f, "re-enabled, ch=" + juce::String (ch));
        }
    }

    void testBypassIsClickFreeAndWarm()
    {
        begin ("Module bypass crossfades without clicks and keeps the module warm");
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            Counters counters;
            ChainRig r (sr, 2);
            r.add ("loud", make<DelayScaleModule> (64, 4.0f, &counters));          // wet is 4x the dry level
            r.prepare();

            const int total = (int) (sr * 0.6);
            const auto in = sine (2, total, sr, 1000.0, 0.25f);
            auto out = in;

            const auto pickIndex = [&] (double fromSeconds)
            {
                int i = (int) (sr * fromSeconds);
                while (std::abs (std::sin (2.0 * kPi * 1000.0 * (double) (i - 64) / sr)) < 0.9) ++i;   // large signal: a hard switch would jump
                return i;
            };
            const int on = pickIndex (0.2), off = pickIndex (0.4);

            r.run (out, 0, on, 256);
            r.chain.setModuleBypass ("loud", true);
            r.run (out, on, off - on, 256);
            r.chain.setModuleBypass ("loud", false);
            r.run (out, off, total - off, 256);

            const float natural   = (float) (2.0 * kPi * 1000.0 / sr) * 1.0f;      // wet amplitude = 1.0
            const float crossfade = 1.25f / (float) (0.02 * sr);                   // |wet - dry| / ramp length
            for (int ch = 0; ch < 2; ++ch)
                expect (maxStep (out, ch) < 1.3f * (natural + crossfade),
                        "click at sr=" + juce::String (sr) + " step=" + juce::String (maxStep (out, ch)));

            expectEquals (counters.samples, (long) total, "module must keep processing while bypassed (warm bypass)");
        }
    }

    // ------------------------------------------------------------------------------------------
    void testReorderNeverDropsOut()
    {
        begin ("Reordering never mutes the signal and never clicks (DC probe)");
        ChainRig r;
        r.add ("a", make<ScaleModule> (2.0f));
        r.add ("b", make<OffsetModule> (0.3f));
        r.prepare();

        auto buf = dc (2, 48000, 0.5f);
        r.run (buf, 0, 9600, 480);
        expect (r.chain.requestOrder ({ "b", "a" }));
        r.run (buf, 9600, 38400, 480);

        // dry = 0.5, old chain = 1.3, new chain = 1.6.  The output may only travel between them.
        for (int ch = 0; ch < 2; ++ch)
        {
            expect (minValue (buf, ch) >= 0.5f - 1.0e-5f, "dropped below the dry level: " + juce::String (minValue (buf, ch)));
            expect (maxValue (buf, ch) <= 1.6f + 1.0e-5f);
            expect (maxStep (buf, ch) < 0.003f, "step " + juce::String (maxStep (buf, ch)));
            expectWithinAbsoluteError (buf.getSample (ch, 47999), 1.6f, 1.0e-5f);
        }
        expect (allFinite (buf));
        expect (! r.chain.isTransitioning());
        expect (r.chain.getActiveOrder() == juce::StringArray { "b", "a" });
    }

    void testReorderWithLatencyMatchesGolden()
    {
        begin ("Reorder with latent modules is click-free and converges to the exact new-order result");
        const double sr = 48000.0;
        const int total = 48000, requestAt = 12000;
        const auto in = sine (2, total, sr, 1000.0, 0.2f);

        const auto build = [] (ChainRig& r)
        {
            r.add ("d", make<DelayScaleModule> (64, 2.0f));
            r.add ("o", make<OffsetModule> (0.1f));
        };

        ChainRig a;  build (a);  a.prepare();
        auto outA = in;
        a.run (outA, 0, requestAt, 480);
        expect (a.chain.requestOrder ({ "o", "d" }));
        a.run (outA, requestAt, total - requestAt, 480);

        ChainRig golden;  build (golden);  golden.chain.restoreOrder ({ "o", "d" });  golden.prepare();
        auto outG = in;
        golden.run (outG, 0, total, 480);

        expect (maxAbsDiff (outA, outG, requestAt + 4000) < 1.0e-6f, "did not converge to the golden result");

        const float natural = (float) (2.0 * kPi * 1000.0 / sr) * 0.4f;
        for (int ch = 0; ch < 2; ++ch)
            expect (maxStep (outA, ch) < 1.3f * (natural + 0.002f), "click: step=" + juce::String (maxStep (outA, ch)));
        expect (allFinite (outA));
    }

    void testRapidReorderRequests()
    {
        begin ("Rapid, conflicting reorder requests stay stable; the latest request wins");
        const double sr = 48000.0;
        const int warmup = 4800, stormLength = 48000, quietLength = 24000;
        const int total = warmup + stormLength + quietLength;

        const auto build = [] (ChainRig& r)
        {
            r.add ("a", make<ScaleModule> (1.5f));
            r.add ("b", make<OffsetModule> (0.05f));
            r.add ("c", make<DelayScaleModule> (32, 1.0f));
        };

        const juce::StringArray perms[] = { { "a", "b", "c" }, { "a", "c", "b" }, { "b", "a", "c" },
                                            { "b", "c", "a" }, { "c", "a", "b" }, { "c", "b", "a" } };
        juce::Random rng (42);

        ChainRig r;  build (r);  r.prepare();
        auto buf = sine (2, total, sr, 220.0, 0.3f);

        r.run (buf, 0, warmup, 480);                                 // let the module start-up transient pass
        juce::StringArray last;
        for (int pos = warmup; pos < warmup + stormLength; pos += 100)   // a new request every 100 samples (~2 ms)
        {
            last = perms[rng.nextInt (6)];
            expect (r.chain.requestOrder (last));
            r.run (buf, pos, 100, 100);
        }
        r.run (buf, warmup + stormLength, quietLength, 480);          // then no further requests

        for (int ch = 0; ch < 2; ++ch)
        {
            expect (maxStep (buf, ch, warmup) < 0.05f, "step " + juce::String (maxStep (buf, ch, warmup)));
            expect (maxValue (buf, ch) < 1.0f && minValue (buf, ch) > -1.0f);
        }
        expect (allFinite (buf));
        expect (r.chain.getActiveOrder() == last, "active order must be the last request");
        expect (! r.chain.isTransitioning());

        ChainRig golden;  build (golden);  golden.chain.restoreOrder (last);  golden.prepare();
        auto expected = sine (2, total, sr, 220.0, 0.3f);
        golden.run (expected, 0, total, 480);
        expect (maxAbsDiff (buf, expected, warmup + stormLength + 6000) < 1.0e-6f,
                "final output does not match the last requested order");
    }

    // ------------------------------------------------------------------------------------------
    void testBlockSizeIndependence()
    {
        begin ("Results (including bypass and routing transitions) do not depend on the host block size");
        const double sr = 48000.0;
        const int total = 48000;
        const auto input = sine (2, total, sr, 440.0, 0.3f);

        struct Event { int at; int kind; };           // 0 bypass o on, 1 reorder, 2 global on, 3 global off, 4 bypass o off
        const Event events[] = { { 4800, 0 }, { 12000, 1 }, { 24000, 2 }, { 30000, 3 }, { 36000, 4 } };

        const auto render = [&] (int block)
        {
            ChainRig r;
            r.add ("d", make<DelayScaleModule> (64, 2.0f));
            r.add ("o", make<OffsetModule> (0.1f));
            r.add ("s", make<ScaleModule> (0.5f));
            r.prepare();

            auto out = input;
            int pos = 0;
            for (auto& e : events)
            {
                r.run (out, pos, e.at - pos, block);
                pos = e.at;
                switch (e.kind)
                {
                    case 0: r.chain.setModuleBypass ("o", true); break;
                    case 1: r.chain.requestOrder ({ "o", "d", "s" }); break;
                    case 2: r.chain.setGlobalBypass (true); break;
                    case 3: r.chain.setGlobalBypass (false); break;
                    default: r.chain.setModuleBypass ("o", false); break;
                }
            }
            r.run (out, pos, total - pos, block);
            return out;
        };

        const auto reference = render (512);
        for (int block : { 1, 7, 64, 480, 2048, 5000, 10000 })
            expect (maxAbsDiff (reference, render (block)) < 1.0e-6f, "block=" + juce::String (block));
    }

    void testAlignmentAtAllSampleRatesAndChannelCounts()
    {
        begin ("Latency alignment holds at every sample rate and for mono and stereo");
        for (double sr : kRates)
            for (int ch : { 1, 2 })
            {
                ChainRig r (sr, ch);
                r.add ("d", make<DelayScaleModule> (64, 1.0f));
                r.add ("s", make<ScaleModule> (1.0f));
                r.prepare();
                const int at = 3000, total = 5000;
                auto buf = impulse (ch, total, at);
                r.run (buf, 0, total, 777);
                for (int c = 0; c < ch; ++c)
                    expectEquals (peakIndex (buf, c), at + 64, "sr=" + juce::String (sr) + " ch=" + juce::String (ch));
            }
    }

    void testResetAndWarmCounters()
    {
        begin ("Modules are reset exactly once per applied reorder and never on a no-op request");
        Counters ca, cb;
        ChainRig r;
        r.add ("a", make<ScaleModule> (2.0f, &ca));
        r.add ("b", make<OffsetModule> (0.3f, &cb));
        r.prepare();
        const int baseA = ca.resets, baseB = cb.resets;

        auto buf = dc (2, 24000, 0.5f);
        r.run (buf, 0, 6000, 480);
        r.chain.setModuleBypass ("a", true);
        r.run (buf, 6000, 6000, 480);
        r.chain.setModuleBypass ("a", false);
        expectEquals (ca.resets, baseA, "bypass toggling must not reset");

        expect (r.chain.requestOrder (r.chain.getActiveOrder()));        // same order: nothing to do
        r.run (buf, 12000, 6000, 480);
        expect (! r.chain.isTransitioning());
        expectEquals (ca.resets, baseA, "no-op request must not reset");

        expect (r.chain.requestOrder ({ "b", "a" }));
        r.run (buf, 18000, 6000, 480);
        expectEquals (ca.resets, baseA + 1);
        expectEquals (cb.resets, baseB + 1);
        expectEquals (ca.samples, 24000L, "module a must have processed every sample, even while bypassed");
    }

    void testNoAllocationDuringTransitions()
    {
        begin ("process() performs no heap allocation during bypass and routing transitions");
        if (! synthcat::test::trackingAvailable())
        {
            skip ("allocation tracking is not available on this platform/build");
            return;
        }
        logMessage ("  allocation tracking coverage: " + juce::String (synthcat::test::allocationCoverageDescription()));

        ChainRig r;
        r.add ("d", make<DelayScaleModule> (64, 2.0f));
        r.add ("o", make<OffsetModule> (0.1f));
        r.add ("s", make<ScaleModule> (0.5f));
        r.prepare();
        auto buf = sine (2, 96000, 48000.0, 440.0, 0.3f);

        juce::StringArray perms[] = { { "d", "o", "s" }, { "s", "o", "d" }, { "o", "s", "d" } };
        long allocations = 0;
        for (int block = 0; block < 200; ++block)
        {
            // control-side calls allocate (message thread) and are deliberately outside the counter
            if (block % 7 == 0)  r.chain.setModuleBypass ("o", (block / 7) % 2 == 0);
            if (block % 11 == 0) r.chain.requestOrder (perms[(block / 11) % 3]);
            if (block % 13 == 0) r.chain.setGlobalBypass ((block / 13) % 2 == 0);

            float* ptrs[2] = { buf.getWritePointer (0, block * 480), buf.getWritePointer (1, block * 480) };
            synthcat::test::ScopedAllocationCounter counter;
            r.chain.process (ptrs, 2, 480);
            allocations += counter.finish();
        }
        expectEquals (allocations, 0L);
    }

    void testSoak()
    {
        begin ("Soak: 60 s of random bypass / reorder / global-bypass events at random block sizes");
        const double sr = 48000.0;
        const int total = (int) (60 * sr);

        ChainRig r (sr, 1);
        r.add ("a", make<DelayScaleModule> (64, 1.0f));
        r.add ("b", make<OffsetModule> (0.05f));
        r.add ("c", make<ScaleModule> (0.9f));
        r.add ("d", make<DelayScaleModule> (200, 1.0f));
        r.prepare();

        juce::AudioBuffer<float> buf (1, total);
        for (int i = 0; i < total; ++i)
            buf.setSample (0, i, 0.3f * (float) std::sin (2.0 * kPi * 220.0 * i / sr)
                                 + 0.05f * (float) std::sin (2.0 * kPi * 3000.0 * i / sr));

        juce::Random rng (2024);
        const char* ids[] = { "a", "b", "c", "d" };
        int pos = 0, nextEvent = 0, events = 0;
        while (pos < total)
        {
            if (pos >= nextEvent)
            {
                switch (rng.nextInt (3))
                {
                    case 0: r.chain.setModuleBypass (ids[rng.nextInt (4)], rng.nextBool()); break;
                    case 1: { juce::StringArray o { "a", "b", "c", "d" };
                              for (int i = 3; i > 0; --i) std::swap (o.getReference (i), o.getReference (rng.nextInt (i + 1)));
                              r.chain.requestOrder (o); break; }
                    default: r.chain.setGlobalBypass (rng.nextBool()); break;
                }
                nextEvent = pos + 100 + rng.nextInt (2900);
                ++events;
            }
            const int block = juce::jmin (1 + rng.nextInt (4096), total - pos);
            r.run (buf, pos, block, block);
            pos += block;
        }

        expect (events > 500, "scenario too tame: " + juce::String (events) + " events");
        expect (allFinite (buf));
        expect (maxValue (buf, 0) < 1.0f && minValue (buf, 0) > -1.0f, "level out of range");
        expect (maxStep (buf, 0, 2000) < 0.2f, "click detected: step " + juce::String (maxStep (buf, 0, 2000)));
    }
};

static ChainTests chainTests;
