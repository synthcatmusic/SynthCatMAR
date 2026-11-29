#include <cmath>
#include <vector>

#include "DSP/LoudnessMeter/KWeighting.h"
#include "DSP/LoudnessMeter/LoudnessMeter.h"
#include "EbuCases.h"
#include "ReferenceData.h"
#include "SynthCatTest.h"
#include "TestUtils.h"

namespace
{
    using namespace synthcat;
    using namespace synthcat::test;
    using synthcat::dsp::LoudnessMeter;

    /** The 90 s two-channel 'program' signal that tools/reference/make_golden.py also generates. */
    ebu::Audio programSignal (double fs, bool mono = false)
    {
        ebu::Audio a = ebu::makeAudio (fs);
        const int total = (int) std::lround (90.0 * fs);
        a.left.resize ((size_t) total);
        a.right.resize ((size_t) total);

        struct Tone { double f, a, p; };
        const Tone lt[] = { { 220.0, 0.6, 0.0 }, { 1234.5, 0.3, 0.5 }, { 7000.0, 0.1, 1.1 } };
        const Tone rt[] = { { 330.0, 0.5, 0.3 }, { 2345.0, 0.4, 0.0 }, { 11000.0, 0.1, 0.7 } };

        for (int n = 0; n < total; ++n)
        {
            const double t = (double) n / fs;
            double acc = 0.0, level = 0.0, end = 0.0;
            for (auto& seg : reference::kProgramSegments)
            {
                end += seg.seconds;
                if (t < end) { level = std::pow (10.0, seg.levelDb / 20.0); break; }
                acc = end;
            }
            juce::ignoreUnused (acc);
            double l = 0.0, r = 0.0;
            for (auto& x : lt) l += x.a * std::sin (2.0 * kPi * x.f * t + x.p);
            for (auto& x : rt) r += x.a * std::sin (2.0 * kPi * x.f * t + x.p);
            a.left[(size_t) n]  = (float) (level * l);
            a.right[(size_t) n] = mono ? 0.0f : (float) (0.9 * level * r);
        }
        return a;
    }

    void feed (LoudnessMeter& lm, const ebu::Audio& a, int block, int from = 0, int to = -1)
    {
        if (to < 0) to = a.size();
        for (int pos = from; pos < to; pos += block)
        {
            const int n = std::min (block, to - pos);
            const float* ch[2] = { a.left.data() + pos, a.right.data() + pos };
            lm.process (ch, n);
        }
    }
}

class LoudnessMeterTests final : public synthcat::test::SynthCatTest
{
public:
    LoudnessMeterTests() : SynthCatTest ("Phase 3: loudness meter (BS.1770 / R128 / Tech 3341-3342)") {}

    void runTest() override
    {
        testKWeightingAgainstStandard();
        testCalibration();
        testEbuTech3341Regenerated();
        testEbuTech3342Regenerated();
        testProgramAgainstIndependentReference();
        testMonoChannel();
        testBlockSizeIndependence();
        testSampleRates();
        testGatingAndValidity();
        testResetBehaviour();
        testRobustness();
        testLongSession();
    }

private:
    void report (const std::vector<ebu::Check>& checks, const juce::String& label)
    {
        for (auto& c : checks)
            expect (c.ok, label + " " + c.what + ": " + c.detail);
    }

    // ------------------------------------------------------------------------------------------------------
    void testKWeightingAgainstStandard()
    {
        begin ("K-weighting reproduces the coefficient table printed in ITU-R BS.1770 (48 kHz)");
        const auto c = dsp::designKWeighting (48000.0);

        expectWithinAbsoluteError (c.shelf.b0,  1.53512485958697, 1.0e-12);
        expectWithinAbsoluteError (c.shelf.b1, -2.69169618940638, 1.0e-12);
        expectWithinAbsoluteError (c.shelf.b2,  1.19839281085285, 1.0e-12);
        expectWithinAbsoluteError (c.shelf.a1, -1.69065929318241, 1.0e-12);
        expectWithinAbsoluteError (c.shelf.a2,  0.73248077421585, 1.0e-12);
        expectWithinAbsoluteError (c.highPass.b0,  1.0, 1.0e-12);
        expectWithinAbsoluteError (c.highPass.b1, -2.0, 1.0e-12);
        expectWithinAbsoluteError (c.highPass.b2,  1.0, 1.0e-12);
        expectWithinAbsoluteError (c.highPass.a1, -1.99004745483398, 1.0e-12);
        expectWithinAbsoluteError (c.highPass.a2,  0.99007225036621, 1.0e-12);

        // The -0.691 in the loudness formula is the K-weighting gain at ~1 kHz.
        expectWithinAbsoluteError (dsp::kWeightingMagnitudeDb (c, 997.0, 48000.0), 0.691, 0.001);
        // High-frequency shelf is about +4 dB. The RLB high-pass is second order with Q ~ 0.5 (critically damped),
        // so it is -6 dB at its corner frequency (38.1 Hz).
        expectWithinAbsoluteError (dsp::kWeightingMagnitudeDb (c, 10000.0, 48000.0), 4.04, 0.05);
        expectWithinAbsoluteError (dsp::magnitudeDb (c.highPass, 38.13547, 48000.0), -6.0, 0.1);
    }

    void testCalibration()
    {
        begin ("Calibration (Tech 3341 sec. 2.9): 1 kHz stereo sine at -18 dBFS peak reads -18.0 LUFS");
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 20.0, -18.0);
        const auto s = ebu::measure (a);
        logMessage ("  1 kHz / -18 dBFS: M " + juce::String (s.endMomentary, 4) + "  S " + juce::String (s.endShortTerm, 4) + "  I " + juce::String (s.integrated, 4));
        expectWithinAbsoluteError (s.endMomentary, -18.0, 0.1);
        expectWithinAbsoluteError (s.endShortTerm, -18.0, 0.1);
        expectWithinAbsoluteError (s.integrated, -18.0, 0.1);

        // 997 Hz full-scale sine in both channels: z = 1.0 * 10^(0.0691), L = -0.691 + 0.691 = 0.0 LUFS
        auto b = ebu::makeAudio();
        ebu::appendTone (b, 10.0, 0.0, 997.0);
        expectWithinAbsoluteError (ebu::measure (b).endShortTerm, 0.0, 0.01, "full-scale 997 Hz stereo sine");
    }

    void testEbuTech3341Regenerated()
    {
        begin ("EBU Tech 3341 minimum requirements, regenerated from Table 1 (cases 1-5, 9-14)");
        for (int c : { 1, 2, 3, 4, 5, 9, 11, 12, 14 })
            report (ebu::verify3341 (c, ebu::generate3341 (c)), "case " + juce::String (c));

        for (int i = 0; i < 20; ++i)
        {
            report (ebu::verify3341Case10 (ebu::generate3341Case10 (i)), "case 10." + juce::String (i + 1));
            report (ebu::verify3341Case13 (ebu::generate3341Case13 (i)), "case 13." + juce::String (i + 1));
        }
        logMessage ("  not applicable here: case 6 (5.0 channels, only mono/stereo are supported), cases 7 and 8 (authentic programmes: official files only)");
    }

    void testEbuTech3342Regenerated()
    {
        begin ("EBU Tech 3342 loudness range, regenerated from Table 1 (cases 1-4)");
        for (int c = 1; c <= 4; ++c)
            report (ebu::verify3342 (c, ebu::generate3342 (c)), "case " + juce::String (c));
    }

    // ------------------------------------------------------------------------------------------------------
    void testProgramAgainstIndependentReference()
    {
        begin ("90 s programme signal vs the independent NumPy reference (44.1, 48, 96 kHz)");
        for (const auto& ref : reference::kProgramResults)
        {
            const juce::String tag = "fs=" + juce::String (ref.sampleRate);
            const auto a = programSignal (ref.sampleRate);

            LoudnessMeter lm;
            lm.prepare (ref.sampleRate, 2);
            feed (lm, a, 480, 0, (int) std::lround (75.0 * ref.sampleRate));
            const auto at75 = lm.readings();
            feed (lm, a, 480, (int) std::lround (75.0 * ref.sampleRate));
            const auto& r = lm.readings();

            logMessage ("  " + tag + " deviation from reference [LU]: integrated " + juce::String (r.integratedLufs - ref.integrated, 5)
                        + ", LRA " + juce::String (r.loudnessRangeLu - ref.lra, 5)
                        + ", max M " + juce::String (r.momentaryMaxLufs - ref.maxMomentary, 5)
                        + ", max S " + juce::String (r.shortTermMaxLufs - ref.maxShortTerm, 5)
                        + ", M@75s " + juce::String (at75.momentaryLufs - ref.momentary75, 5)
                        + ", S@75s " + juce::String (at75.shortTermLufs - ref.shortTerm75, 5)
                        + ", vs pyloudnorm " + juce::String (r.integratedLufs - ref.pyloudnormIntegrated, 4));
            expectWithinAbsoluteError (r.integratedLufs, ref.integrated, 0.003, tag + " integrated");
            expectWithinAbsoluteError (r.loudnessRangeLu, ref.lra, 0.02, tag + " loudness range");
            expectWithinAbsoluteError (r.momentaryMaxLufs, ref.maxMomentary, 0.003, tag + " max momentary");
            expectWithinAbsoluteError (r.shortTermMaxLufs, ref.maxShortTerm, 0.003, tag + " max short-term");
            expectWithinAbsoluteError (r.rmsIntegratedDb, ref.rmsIntegratedDb, 0.003, tag + " RMS since reset");

            expectWithinAbsoluteError (at75.momentaryLufs, ref.momentary75, 0.003, tag + " momentary @75 s");
            expectWithinAbsoluteError (at75.shortTermLufs, ref.shortTerm75, 0.003, tag + " short-term @75 s");
            expectWithinAbsoluteError (at75.rms400Db[0], ref.rms400L75, 0.003, tag + " RMS 400 ms L @75 s");
            expectWithinAbsoluteError (at75.rms400Db[1], ref.rms400R75, 0.003, tag + " RMS 400 ms R @75 s");
            expectWithinAbsoluteError (at75.rms3sDb, ref.rms3s75, 0.003, tag + " RMS 3 s @75 s");
            expectWithinAbsoluteError (at75.samplePeak3sDb, ref.peak3s75, 0.002, tag + " sample peak 3 s @75 s");

            // Third-party cross-check. pyloudnorm's RLB filter deviates ~0.04 dB from the BS.1770 table (see
            // tools/reference/kweight_check.py), so it can only confirm the result to within 0.06 LU.
            expectWithinAbsoluteError (r.integratedLufs, ref.pyloudnormIntegrated, 0.06, tag + " vs pyloudnorm");
        }
    }

    void testMonoChannel()
    {
        begin ("Mono (single centre channel, weight 1.0) vs reference; dual-mono reads +3.01 LU");
        const auto a = programSignal (48000.0, true);
        LoudnessMeter lm;
        lm.prepare (48000.0, 1);
        feed (lm, a, 480);
        expectWithinAbsoluteError (lm.readings().integratedLufs, reference::kProgramMono48kIntegrated, 0.003);
        expectWithinAbsoluteError (lm.readings().loudnessRangeLu, reference::kProgramMono48kLra, 0.02);

        auto tone = ebu::makeAudio();
        ebu::appendTone (tone, 10.0, -23.0);
        LoudnessMeter mono, stereo;
        mono.prepare (48000.0, 1);
        stereo.prepare (48000.0, 2);
        feed (mono, tone, 480);
        feed (stereo, tone, 480);
        expectWithinAbsoluteError (stereo.readings().shortTermLufs - mono.readings().shortTermLufs, 3.0103, 0.001);
    }

    void testBlockSizeIndependence()
    {
        begin ("Every reading is bit-identical for any host block size (1 ... 10000)");
        const auto a = programSignal (48000.0);
        LoudnessMeter ref;
        ref.prepare (48000.0, 2);
        feed (ref, a, 480);
        const auto& r0 = ref.readings();

        for (int block : { 1, 7, 100, 479, 1000, 4800, 10000 })
        {
            LoudnessMeter lm;
            lm.prepare (48000.0, 2);
            feed (lm, a, block);
            const auto& r = lm.readings();
            expect (r.integratedLufs == r0.integratedLufs && r.loudnessRangeLu == r0.loudnessRangeLu
                    && r.momentaryLufs == r0.momentaryLufs && r.shortTermLufs == r0.shortTermLufs
                    && r.momentaryMaxLufs == r0.momentaryMaxLufs && r.shortTermMaxLufs == r0.shortTermMaxLufs
                    && r.rmsIntegratedDb == r0.rmsIntegratedDb && r.rms3sDb == r0.rms3sDb,
                    "block=" + juce::String (block));
        }
    }

    void testSampleRates()
    {
        begin ("A 1 kHz -23 dBFS stereo sine reads -23.0 LUFS at every sample rate (44.1 - 192 kHz)");
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            auto a = ebu::makeAudio (fs);
            ebu::appendTone (a, 8.0, -23.0);
            const auto s = ebu::measure (a);
            expectWithinAbsoluteError (s.endMomentary, -23.0, 0.05, "momentary fs=" + juce::String (fs));
            expectWithinAbsoluteError (s.endShortTerm, -23.0, 0.05, "short-term fs=" + juce::String (fs));
            expectWithinAbsoluteError (s.integrated, -23.0, 0.05, "integrated fs=" + juce::String (fs));
        }
    }

    void testGatingAndValidity()
    {
        begin ("Absolute / relative gating and validity flags");
        {   // below the absolute gate: no integrated value at all
            auto a = ebu::makeAudio();
            ebu::appendTone (a, 30.0, -75.0);
            const auto s = ebu::measure (a);
            expect (! s.integratedValid, "-75 LUFS is below the -70 LUFS absolute gate");
            expect (s.lraValid == false);
        }
        {   // silence around a tone never changes the integrated value
            auto a = ebu::makeAudio();
            ebu::appendSilence (a, 15.0); ebu::appendTone (a, 20.0, -23.0); ebu::appendSilence (a, 15.0);
            expectWithinAbsoluteError (ebu::measure (a).integrated, -23.0, 0.1);
        }
        {   // relative gate: a quiet passage 15 LU below does not drag the result down
            auto loud = ebu::makeAudio();  ebu::appendTone (loud, 30.0, -20.0);
            auto mixed = ebu::makeAudio(); ebu::appendTone (mixed, 30.0, -20.0); ebu::appendTone (mixed, 10.0, -45.0);
            expectWithinAbsoluteError (ebu::measure (mixed).integrated, ebu::measure (loud).integrated, 0.06, "quiet passage must be gated out");
        }
        {   // validity: windows fill progressively
            auto a = ebu::makeAudio();
            ebu::appendTone (a, 5.0, -23.0);
            LoudnessMeter lm; lm.prepare (48000.0, 2);
            feed (lm, a, 480, 0, 48000 * 0 + 14400);                 // 0.3 s
            expect (! lm.readings().momentaryValid && ! lm.readings().shortTermValid && ! lm.readings().integratedValid);
            feed (lm, a, 480, 14400, 24000);                          // 0.5 s
            expect (lm.readings().momentaryValid && ! lm.readings().shortTermValid && lm.readings().integratedValid);
            feed (lm, a, 480, 24000, 160000);                         // 3.33 s
            expect (lm.readings().shortTermValid && lm.readings().rangeValid && ! lm.readings().rangeStable,
                    "LRA must be flagged unstable during the first 60 s (Tech 3341 sec. 2.4)");
        }
        {   // LRA flagged stable after 60 s
            auto a = ebu::makeAudio();
            ebu::appendTone (a, 61.0, -23.0);
            expect (ebu::measure (a).lraValid);
            LoudnessMeter lm; lm.prepare (48000.0, 2); feed (lm, a, 480);
            expect (lm.readings().rangeStable);
        }
        {   // silence: windows are valid but read -infinity
            auto a = ebu::makeAudio();
            ebu::appendSilence (a, 5.0);
            LoudnessMeter lm; lm.prepare (48000.0, 2); feed (lm, a, 480);
            expect (lm.readings().momentaryValid && std::isinf (lm.readings().momentaryLufs) && lm.readings().momentaryLufs < 0.0);
            expect (! lm.readings().integratedValid);
        }
    }

    void testResetBehaviour()
    {
        begin ("Reset clears every measurement; afterwards the meter behaves exactly like a new one");
        const auto a = programSignal (48000.0);
        LoudnessMeter used, fresh;
        used.prepare (48000.0, 2);
        fresh.prepare (48000.0, 2);

        feed (used, a, 480, 0, 48000 * 40);
        used.reset();
        const auto& cleared = used.readings();
        expect (! cleared.momentaryValid && ! cleared.shortTermValid && ! cleared.integratedValid && ! cleared.rangeValid);
        expect (std::isinf (cleared.momentaryMaxLufs) && std::isinf (cleared.shortTermMaxLufs));
        expectEquals (cleared.elapsedSeconds, 0.0);

        feed (used, a, 480);
        feed (fresh, a, 480);
        expect (used.readings().integratedLufs == fresh.readings().integratedLufs
                && used.readings().loudnessRangeLu == fresh.readings().loudnessRangeLu
                && used.readings().momentaryMaxLufs == fresh.readings().momentaryMaxLufs,
                "post-reset result must be bit-identical to a fresh meter");
    }

    void testRobustness()
    {
        begin ("NaN, infinity and absurd values cannot poison the measurement");
        auto a = ebu::makeAudio();
        ebu::appendTone (a, 5.0, -23.0);
        for (int i = 1000; i < 1100; ++i)
        {
            a.left[(size_t) i]  = (i % 3 == 0) ? std::nanf ("") : (i % 3 == 1 ? INFINITY : -INFINITY);
            a.right[(size_t) i] = 1.0e30f;
        }
        ebu::appendTone (a, 10.0, -23.0);

        const auto s = ebu::measure (a);
        expect (std::isfinite (s.endMomentary) && std::isfinite (s.endShortTerm) && std::isfinite (s.integrated));
        expectWithinAbsoluteError (s.endMomentary, -23.0, 0.1, "meter must recover after bad samples");
    }

    void testLongSession()
    {
        begin ("Long session: one hour of -23 dBFS tone stays at -23.0 LUFS (no drift, no growth)");
        LoudnessMeter lm;
        lm.prepare (48000.0, 2);

        auto minute = ebu::makeAudio();
        ebu::appendTone (minute, 60.0, -23.0);
        for (int m = 0; m < 60; ++m)
            feed (lm, minute, 480);

        const auto& r = lm.readings();
        expectWithinAbsoluteError (r.integratedLufs, -23.0, 0.01, "integrated after 1 h");
        expectWithinAbsoluteError (r.shortTermLufs, -23.0, 0.01, "short-term after 1 h");
        expectWithinAbsoluteError (r.loudnessRangeLu, 0.0, 0.02, "range of a constant tone");
        expectWithinAbsoluteError (r.elapsedSeconds, 3600.0, 0.5);
        expectWithinAbsoluteError (r.rmsIntegratedDb, -26.0103, 0.01, "RMS of the sine since reset");
    }
};

static LoudnessMeterTests loudnessMeterTests;
