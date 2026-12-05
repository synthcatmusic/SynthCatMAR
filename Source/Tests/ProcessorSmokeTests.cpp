#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>

#include "AllocationTracker.h"
#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "TestModules.h"

namespace
{
    namespace pid = synthcat::params::id;

    constexpr double kRates[]      = { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
    constexpr int    kBlockSizes[] = { 1, 7, 64, 480, 512, 2048, 4096, 5000, 10000 };
    int expectedLatency (double sr) { return 112 + 264 + static_cast<int> (std::llround (sr * .020)) + 1040; }
    constexpr int kLatency = 2376; // 48 kHz
    constexpr double kPi           = 3.14159265358979323846;

    juce::AudioBuffer<float> makeSine (int channels, int numSamples, double sr, double freq, float amp)
    {
        juce::AudioBuffer<float> b (channels, numSamples);
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < numSamples; ++i)
                b.setSample (ch, i, amp * (float) std::sin (2.0 * kPi * freq * (double) i / sr));
        return b;
    }

    juce::AudioBuffer<float> makeDC (int channels, int numSamples, float value)
    {
        juce::AudioBuffer<float> b (channels, numSamples);
        for (int ch = 0; ch < channels; ++ch)
            juce::FloatVectorOperations::fill (b.getWritePointer (ch), value, numSamples);
        return b;
    }

    struct Rig
    {
        SynthCatProcessor proc;

        Rig (double sr, int block, int channels, bool prepare = true)
        {
            const auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (set);
            layout.inputBuses.add (juce::AudioChannelSet::disabled());
            layout.outputBuses.add (set);
            const bool layoutApplied = proc.setBusesLayout (layout);
            jassert (layoutApplied);
            juce::ignoreUnused (layoutApplied);
            proc.setRateAndBufferSizeDetails (sr, block);
            if (prepare)
                proc.prepareToPlay (sr, block);
        }

        void setDb (const char* id, float db)
        {
            auto* p = proc.apvts.getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (db));
        }

        void setBypass (bool on) { proc.apvts.getParameter (pid::globalBypass)->setValueNotifyingHost (on ? 1.0f : 0.0f); }
        float raw (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); }
    };

    void processRange (SynthCatProcessor& p, juce::AudioBuffer<float>& buf, int start, int num, int block)
    {
        juce::MidiBuffer midi;
        for (int pos = 0; pos < num; pos += block)
        {
            const int n = juce::jmin (block, num - pos);
            juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), start + pos, n);
            p.processBlock (view, midi);
        }
    }

    float rms (const juce::AudioBuffer<float>& b, int ch, int start, int num)
    {
        double sum = 0.0;
        const float* d = b.getReadPointer (ch, start);
        for (int i = 0; i < num; ++i)
            sum += (double) d[i] * d[i];
        return (float) std::sqrt (sum / num);
    }

    float maxAbsDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float m = 0.0f;
        for (int ch = 0; ch < a.getNumChannels(); ++ch)
            for (int i = 0; i < a.getNumSamples(); ++i)
                m = juce::jmax (m, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        return m;
    }

    float maxStep (const juce::AudioBuffer<float>& b, int ch, int start = 1)
    {
        float m = 0.0f;
        for (int i = juce::jmax (1, start); i < b.getNumSamples(); ++i)
            m = juce::jmax (m, std::abs (b.getSample (ch, i) - b.getSample (ch, i - 1)));
        return m;
    }

    bool allFinite (const juce::AudioBuffer<float>& b)
    {
        for (int ch = 0; ch < b.getNumChannels(); ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i)
                if (! std::isfinite (b.getSample (ch, i)))
                    return false;
        return true;
    }
}

class ProcessorSmokeTests final : public synthcat::test::SynthCatTest
{
public:
    ProcessorSmokeTests() : SynthCatTest ("Phase 1: processor skeleton (regression)") {}

    void runTest() override
    {
        testMetadataAndLayouts();
        testUnityIsBitExact();
        testGainAccuracy();
        testGainRampIsSmooth();
        testBypassIsClickFree();
        testMonoAndChannelIndependence();
        testSilenceLowLevelAndDenormals();
        testBlockSizeIndependence();
        testStatePersistence();
        testHostLatencyAndGlobalBypassAlignment();
        testAllocationTrackerWorks();
        testNoAllocationInProcessBlock();
    }

private:
    void testMetadataAndLayouts()
    {
        begin ("Metadata, parameters and bus layouts");
        Rig rig (48000.0, 512, 2);

        expectEquals (rig.proc.getLatencySamples(), kLatency);
        expectEquals (rig.proc.getParameters().size(), 43); // append-only detector source, sidechain filters, Auto Release, Lookahead and Style
        expect (rig.proc.getBypassParameter() != nullptr, "host bypass parameter must be exposed");

        using Layout = juce::AudioProcessor::BusesLayout;
        const auto make = [] (juce::AudioChannelSet in, juce::AudioChannelSet out)
        {
            Layout l; l.inputBuses.add (in); l.inputBuses.add (juce::AudioChannelSet::disabled());
            l.outputBuses.add (out); return l;
        };
        expect (rig.proc.isBusesLayoutSupported (make (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo())));
        expect (rig.proc.isBusesLayoutSupported (make (juce::AudioChannelSet::mono(), juce::AudioChannelSet::mono())));
        expect (! rig.proc.isBusesLayoutSupported (make (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo())));
        expect (! rig.proc.isBusesLayoutSupported (make (juce::AudioChannelSet::create5point1(), juce::AudioChannelSet::create5point1())));
    }

    void testUnityIsBitExact()
    {
        begin ("Unity gain is bit-exact for all sample rates, block sizes and channel counts");
        int failures = 0;

        for (double sr : kRates)
            for (int block : kBlockSizes)
                for (int channels : { 1, 2 })
                {
                    Rig rig (sr, block, channels);
                    const auto in = makeSine (channels, (int) (sr * 0.25), sr, 997.0, 0.5f);
                    auto out = in;
                    processRange (rig.proc, out, 0, out.getNumSamples(), block);

                    const int latency = expectedLatency (sr);
                    expectEquals (rig.proc.getLatencySamples(), latency);
                    bool exact = true;
                    for (int ch = 0; ch < channels; ++ch)
                        for (int i = 0; i < out.getNumSamples(); ++i)
                            exact = exact && out.getSample (ch, i) == (i < latency ? 0.0f : in.getSample (ch, i-latency));
                    if (! exact)
                    {
                        ++failures;
                        logMessage ("  mismatch at sr=" + juce::String (sr) + " block=" + juce::String (block)
                                    + " ch=" + juce::String (channels));
                    }
                }

        expectEquals (failures, 0);
    }

    void testGainAccuracy()
    {
        begin ("Input/output gain accuracy (+12 dB in, -6 dB out = +6.0000 dB)");
        for (double sr : kRates)
        {
            Rig rig (sr, 512, 2);
            rig.setDb (pid::inputGain, 12.0f);
            rig.setDb (pid::outputGain, -6.0f);

            const int n = (int) (sr * 0.5), tail = (int) (sr * 0.1);
            const auto in = makeSine (2, n, sr, 1000.0, 0.25f);
            auto out = in;
            processRange (rig.proc, out, 0, n, 512);

            for (int ch = 0; ch < 2; ++ch)
            {
                const float ratioDb = juce::Decibels::gainToDecibels (rms (out, ch, n - tail, tail) / rms (in, ch, n - tail, tail));
                expectWithinAbsoluteError (ratioDb, 6.0f, 0.001f, "sr=" + juce::String (sr) + " ch=" + juce::String (ch));
            }
        }
    }

    void testGainRampIsSmooth()
    {
        begin ("Gain changes are ramped (no zipper noise) and land exactly on target");
        for (double sr : kRates)
        {
            Rig rig (sr, 64, 1);
            rig.setDb (pid::inputGain, 12.0f);

            auto buf = makeDC (1, (int) (sr * 0.2), 0.1f);
            processRange (rig.proc, buf, 0, buf.getNumSamples(), 64);

            const float target = 0.1f * juce::Decibels::decibelsToGain (12.0f);
            expect (maxStep (buf, 0, expectedLatency (sr)+1) < 2.0e-3f, "step too large at sr=" + juce::String (sr));
            expectWithinAbsoluteError (buf.getSample (0, buf.getNumSamples() - 1), target, 1.0e-5f);

            bool monotonic = true;
            for (int i = 1; i < buf.getNumSamples(); ++i)
                monotonic = monotonic && buf.getSample (0, i) >= buf.getSample (0, i - 1);
            expect (monotonic, "ramp must be monotonic at sr=" + juce::String (sr));
        }
    }

    void testBypassIsClickFree()
    {
        begin ("Global bypass crossfades without clicks and is transparent when settled");
        for (double sr : kRates)
        {
            Rig rig (sr, 256, 2);
            rig.setDb (pid::inputGain, 12.0f);               // wet = 4x louder than dry, so a hard switch would be obvious

            const int n = (int) (sr * 0.6);
            const auto in = makeSine (2, n, sr, 1000.0, 0.5f);
            auto out = in;

            const int seg1 = (int) (sr * 0.2), seg2 = (int) (sr * 0.2);
            processRange (rig.proc, out, 0, seg1, 256);                       // processed (+12 dB)
            rig.setBypass (true);
            processRange (rig.proc, out, seg1, seg2, 256);                    // fade to dry
            rig.setBypass (false);
            processRange (rig.proc, out, seg1 + seg2, n - seg1 - seg2, 256);  // fade back to processed

            const float naturalMaxSlope = (float) (2.0 * kPi * 1000.0 / sr) * 2.0f;   // 2.0 = wet amplitude
            for (int ch = 0; ch < 2; ++ch)
                expect (maxStep (out, ch) < naturalMaxSlope * 1.3f,
                        "click detected at sr=" + juce::String (sr) + " step=" + juce::String (maxStep (out, ch)));

            // Bypassed and settled: output must equal the input exactly.
            Rig rig2 (sr, 256, 2);
            rig2.setDb (pid::inputGain, 12.0f);
            rig2.setBypass (true);
            auto out2 = in;
            processRange (rig2.proc, out2, 0, n, 256);
            float settledDiff = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = (int) (sr * 0.1); i < n; ++i)
                    settledDiff = juce::jmax (settledDiff, std::abs (out2.getSample (ch, i) - in.getSample (ch, i-expectedLatency (sr))));
            expectEquals (settledDiff, 0.0f);
        }
    }

    void testMonoAndChannelIndependence()
    {
        begin ("Mono operation and channel independence");
        {
            Rig rig (48000.0, 512, 1);
            rig.setDb (pid::inputGain, 6.0f);
            const auto in = makeSine (1, 24000, 48000.0, 1000.0, 0.25f);
            auto out = in;
            processRange (rig.proc, out, 0, 24000, 512);
            expectWithinAbsoluteError (juce::Decibels::gainToDecibels (rms (out, 0, 12000, 12000) / rms (in, 0, 12000, 12000)),
                                       6.0f, 0.001f);
        }
        {
            Rig rig (48000.0, 512, 2);
            rig.setDb (pid::inputGain, 6.0f);
            auto buf = makeSine (2, 24000, 48000.0, 1000.0, 0.25f);
            buf.clear (1, 0, 24000);                                   // right channel silent
            processRange (rig.proc, buf, 0, 24000, 512);
            expectEquals (buf.getMagnitude (1, 0, 24000), 0.0f);        // nothing may leak into silent channel
            expect (buf.getMagnitude (0, 0, 24000) > 0.4f);
        }
    }

    void testSilenceLowLevelAndDenormals()
    {
        begin ("Silence, very low-level and denormal input stay finite and clean");
        Rig rig (48000.0, 512, 2);
        rig.setDb (pid::inputGain, 24.0f);
        rig.setDb (pid::outputGain, 24.0f);

        auto silence = makeDC (2, 48000, 0.0f);
        processRange (rig.proc, silence, 0, 48000, 512);
        expectEquals (silence.getMagnitude (0, 48000), 0.0f);

        auto denormals = makeDC (2, 48000, 1.0e-40f);                  // subnormal float
        processRange (rig.proc, denormals, 0, 48000, 512);
        expect (allFinite (denormals));
        expect (denormals.getMagnitude (0, 48000) < 1.0e-30f);

        auto tiny = makeDC (2, 48000, 1.0e-12f);                       // -240 dBFS
        processRange (rig.proc, tiny, 0, 48000, 512);
        expect (allFinite (tiny));
        expectWithinAbsoluteError (tiny.getSample (0, 47999), 1.0e-12f * juce::Decibels::decibelsToGain (48.0f), 1.0e-9f);
    }

    void testBlockSizeIndependence()
    {
        begin ("Output does not depend on the host block size");
        const double sr = 48000.0;
        const auto in = makeSine (2, 48000, sr, 440.0, 0.3f);

        auto reference = in;
        {
            Rig rig (sr, 512, 2);
            rig.setDb (pid::inputGain, 9.0f);
            rig.setBypass (false);
            processRange (rig.proc, reference, 0, 48000, 512);
        }

        for (int block : kBlockSizes)
        {
            Rig rig (sr, block, 2);
            rig.setDb (pid::inputGain, 9.0f);
            auto out = in;
            processRange (rig.proc, out, 0, 48000, block);
            expect (maxAbsDiff (reference, out) <= 1.0e-7f, "block=" + juce::String (block));
        }
    }

    void testStatePersistence()
    {
        begin ("State save/restore, including restore-before-prepare and corrupt data");

        Rig a (48000.0, 512, 2);
        a.setDb (pid::inputGain, 3.5f);
        a.setDb (pid::outputGain, -7.2f);
        a.setBypass (true);

        juce::MemoryBlock blob;
        a.proc.getStateInformation (blob);
        expect (blob.getSize() > 0);

        Rig b (48000.0, 512, 2, false);                                 // host: setState, then prepareToPlay
        b.proc.setStateInformation (blob.getData(), (int) blob.getSize());
        b.proc.prepareToPlay (48000.0, 512);

        expectWithinAbsoluteError (b.raw (pid::inputGain), 3.5f, 1.0e-4f);
        expectWithinAbsoluteError (b.raw (pid::outputGain), -7.2f, 1.0e-4f);
        expect (b.raw (pid::globalBypass) >= 0.5f);

        // After restore the very first sample must already use restored values (no ramp from defaults).
        Rig c (48000.0, 512, 2, false);
        c.setDb (pid::inputGain, 6.0f);
        juce::MemoryBlock blobC;
        c.proc.getStateInformation (blobC);
        Rig d (48000.0, 512, 2, false);
        d.proc.setStateInformation (blobC.getData(), (int) blobC.getSize());
        d.proc.prepareToPlay (48000.0, 512);
        auto buf = makeDC (2, kLatency+64, 0.1f);
        processRange (d.proc, buf, 0, kLatency+64, 64);
        expectEquals (buf.getMagnitude (0, 0, kLatency), 0.0f);
        expectWithinAbsoluteError (buf.getSample (0, kLatency), 0.1f * juce::Decibels::decibelsToGain (6.0f), 1.0e-6f);

        // Garbage / foreign state must not crash or alter parameters.
        const char garbage[] = "this is not a valid state blob";
        d.proc.setStateInformation (garbage, (int) sizeof (garbage));
        d.proc.setStateInformation (garbage, 0);
        juce::MemoryBlock foreign;
        juce::XmlElement other ("SOMETHING_ELSE");
        juce::AudioProcessor::copyXmlToBinary (other, foreign);
        d.proc.setStateInformation (foreign.getData(), (int) foreign.getSize());
        expectWithinAbsoluteError (d.raw (pid::inputGain), 6.0f, 1.0e-4f);
    }

    void testHostLatencyAndGlobalBypassAlignment()
    {
        begin ("Host latency is reported and global bypass stays time-aligned (Phase 2)");
        for (double sr : kRates)
        {
            Rig rig (sr, 512, 2, false);
            rig.proc.getChain().addModule ({ "probe_delay", "Probe", synthcat::dsp::Anchor::None, true },
                                           std::make_unique<synthcat::test::DelayScaleModule> (64, 0.5f));
            rig.proc.prepareToPlay (sr, 512);
            const int latency = expectedLatency (sr)+64;
            expectEquals (rig.proc.getLatencySamples(), latency, "reported latency at sr=" + juce::String (sr));

            const int at = (int) (sr * 0.1), total = at + latency + 1000;

            auto active = makeDC (2, total, 0.0f);
            for (int ch = 0; ch < 2; ++ch) active.setSample (ch, at, 1.0f);
            processRange (rig.proc, active, 0, total, 512);
            expectWithinAbsoluteError (active.getSample (0, at + latency), 0.5f, 1.0e-6f, "active: processed impulse");

            rig.setBypass (true);
            auto bypassed = makeDC (2, total, 0.0f);
            for (int ch = 0; ch < 2; ++ch) bypassed.setSample (ch, at, 1.0f);
            processRange (rig.proc, bypassed, 0, total, 512);
            for (int ch = 0; ch < 2; ++ch)
            {
                expectWithinAbsoluteError (bypassed.getSample (ch, at + latency), 1.0f, 1.0e-6f, "bypassed: impulse delayed by the chain latency");
                expectEquals (bypassed.getSample (ch, at), 0.0f, "bypassed: nothing at the undelayed position");
            }
            expectEquals (rig.proc.getLatencySamples(), latency, "latency must not change with bypass");
        }
    }

    void testAllocationTrackerWorks()
    {
        begin ("Allocation tracker self-check (it must actually detect allocations)");
        if (! synthcat::test::trackingAvailable())
        {
            skip ("allocation tracking is not available on this platform/build");
            return;
        }

        long viaNew = 0, viaHeapBlock = 0;
        {
            synthcat::test::ScopedAllocationCounter counter;
            // Call the allocation functions through volatile pointers so an
            // optimizing compiler cannot elide this self-check's new/delete pair.
            void* (*volatile allocate)(std::size_t) = ::operator new;
            void (*volatile deallocate)(void*) noexcept = ::operator delete;
            auto* p = allocate (256 * sizeof(float));
            deallocate (p);
            viaNew = counter.finish();
        }
        {
            synthcat::test::ScopedAllocationCounter counter;
            juce::AudioBuffer<float> b (2, 512);                 // JUCE HeapBlock -> malloc
            b.clear();
            viaHeapBlock = counter.finish();
        }
        logMessage ("  coverage: " + juce::String (synthcat::test::allocationCoverageDescription()));
        expect (viaNew > 0, "operator new was not counted");
        if (synthcat::test::allocationCoverage() == synthcat::test::AllocCoverage::Full)
            expect (viaHeapBlock > 0, "JUCE heap allocation (malloc) was not counted");
        else
            logMessage ("  note: malloc-based allocations are not visible in this build (partial coverage)");
    }

    void testNoAllocationInProcessBlock()
    {
        begin ("processBlock performs no heap allocation (ramping and steady state)");
        if (! synthcat::test::trackingAvailable())
        {
            skip ("allocation tracking is not available on this platform/build");
            return;
        }

        for (int block : { 1, 64, 512, 4096, 10000 })       // 10000 > kMaxChunk exercises chunking
        {
            Rig rig (48000.0, 512, 2);
            auto buf = makeSine (2, 20000, 48000.0, 1000.0, 0.3f);
            juce::MidiBuffer midi;

            rig.setDb (pid::inputGain, 6.0f);
            rig.setBypass (true);

            long allocations = 0;
            {
                synthcat::test::ScopedAllocationCounter counter;
                for (int pos = 0; pos < 20000; pos += block)
                {
                    juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, pos, juce::jmin (block, 20000 - pos));
                    rig.proc.processBlock (view, midi);
                }
                allocations = counter.finish();
            }
            expectEquals (allocations, 0L, "allocations at block=" + juce::String (block));
        }
    }
};

static ProcessorSmokeTests processorSmokeTests;
