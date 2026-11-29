#include <cmath>
#include <vector>

#include "DSP/TruePeakMeter/TruePeakInterpolator.h"
#include "EbuCases.h"
#include "ReferenceData.h"
#include "SynthCatTest.h"
#include "TestUtils.h"

namespace
{
    using namespace synthcat;
    using namespace synthcat::test;
    using synthcat::dsp::TruePeakInterpolator;

    /** Peak of the steady-state response to a periodic signal (the period is fed three times; the last one is measured). */
    double steadyStateTruePeakDb (const std::vector<float>& period, double fs, double* samplePeakDb = nullptr)
    {
        TruePeakInterpolator tp;
        tp.prepare (fs);
        float peak = 0.0f, samplePeak = 0.0f;
        for (int rep = 0; rep < 3; ++rep)
            for (float x : period)
            {
                const auto f = tp.process (x);
                if (rep == 2) { peak = std::max (peak, f.truePeak); samplePeak = std::max (samplePeak, std::abs (x)); }
            }
        if (samplePeakDb != nullptr) *samplePeakDb = 20.0 * std::log10 ((double) samplePeak);
        return 20.0 * std::log10 ((double) peak);
    }

    std::vector<float> periodic (int n, std::function<double (int)> f)
    {
        std::vector<float> v ((size_t) n);
        for (int i = 0; i < n; ++i) v[(size_t) i] = (float) f (i);
        return v;
    }
}

class TruePeakTests final : public synthcat::test::SynthCatTest
{
public:
    TruePeakTests() : SynthCatTest ("Phase 3: true peak (BS.1770 Annex 2 / Tech 3341 cases 15-23)") {}

    void runTest() override
    {
        testOversamplingFactors();
        testPhaseZeroReproducesInput();
        testNeverBelowSamplePeak();
        testEbuCases15to19();
        testEbuCases20to23();
        testAgainstIdealInterpolation();
        testNearNyquist();
        testOtherSampleRates();
        testSilenceAndStability();
    }

private:
    void testOversamplingFactors()
    {
        begin ("Oversampling factor and filter geometry per sample rate");
        expectEquals (TruePeakInterpolator::factorForSampleRate (44100.0), 4);
        expectEquals (TruePeakInterpolator::factorForSampleRate (48000.0), 4);
        expectEquals (TruePeakInterpolator::factorForSampleRate (88200.0), 4);
        expectEquals (TruePeakInterpolator::factorForSampleRate (96000.0), 2);
        expectEquals (TruePeakInterpolator::factorForSampleRate (176400.0), 2);
        expectEquals (TruePeakInterpolator::factorForSampleRate (192000.0), 1);

        TruePeakInterpolator tp;
        tp.prepare (48000.0);
        expectEquals (tp.getTapsPerPhase(), 161);
        expectEquals (tp.getDelaySamples(), 80);
        tp.prepare (96000.0);
        expectEquals (tp.getTapsPerPhase(), 129);
        expectEquals (tp.getDelaySamples(), 64);
    }

    void testPhaseZeroReproducesInput()
    {
        begin ("Phase 0 of the interpolator reproduces the (delayed) input exactly");
        juce::Random rng (7);
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            TruePeakInterpolator tp;
            tp.prepare (fs);
            const int delay = tp.getDelaySamples();
            std::vector<float> x (4000);
            for (auto& v : x) v = rng.nextFloat() * 2.0f - 1.0f;

            int mismatches = 0;
            for (int i = 0; i < (int) x.size(); ++i)
            {
                const auto f = tp.process (x[(size_t) i]);
                if (i >= delay && f.delayedSample != std::abs (x[(size_t) (i - delay)]))
                    ++mismatches;
            }
            expectEquals (mismatches, 0, "fs=" + juce::String (fs));
        }
    }

    void testNeverBelowSamplePeak()
    {
        begin ("The true peak of a frame is never lower than its own sample (random signals)");
        juce::Random rng (11);
        TruePeakInterpolator tp;
        tp.prepare (48000.0);
        int violations = 0;
        for (int i = 0; i < 200000; ++i)
        {
            const auto f = tp.process (rng.nextFloat() * 1.6f - 0.8f);
            if (f.truePeak < f.delayedSample) ++violations;
        }
        expectEquals (violations, 0);
    }

    void testEbuCases15to19()
    {
        begin ("EBU Tech 3341 true-peak cases 15-19 (regenerated; -6.0 / -6.0 / -6.0 / -6.0 / +3.0 dBTP, +0.2/-0.4 dB)");
        for (int c = 15; c <= 19; ++c)
        {
            const auto a = ebu::generateTruePeakCase (c);
            const auto check = ebu::verifyTruePeakCase (c, a);
            expect (check.ok, "case " + juce::String (c) + ": " + check.detail);
        }
    }

    void testEbuCases20to23()
    {
        begin ("EBU Tech 3341 true-peak cases 20-23 (regenerated): peak hidden between samples at every decimation offset");
        for (int offset = 0; offset < 4; ++offset)
        {
            double truthDb = 0.0;
            const auto a = ebu::generateTruePeakCase20to23 (offset, truthDb);
            const double tpDb = ebu::measureTruePeakDb (a);

            double samplePeak = 0.0;
            for (float v : a.left) samplePeak = std::max (samplePeak, (double) std::abs (v));
            const double samplePeakDb = 20.0 * std::log10 (samplePeak);

            logMessage ("  offset " + juce::String (offset) + ": ground truth " + juce::String (truthDb, 3) + " dBTP, meter "
                        + juce::String (tpDb, 3) + " dBTP, sample peak " + juce::String (samplePeakDb, 3) + " dBFS");
            expect (tpDb >= truthDb - 0.4 && tpDb <= truthDb + 0.2,
                    "offset " + juce::String (offset) + ": " + juce::String (tpDb, 3) + " vs ground truth " + juce::String (truthDb, 3));
            expect (tpDb >= samplePeakDb - 1.0e-6, "true peak must not be below the sample peak");
        }
    }

    void testAgainstIdealInterpolation()
    {
        begin ("Accuracy vs ideal band-limited (FFT) interpolation of periodic test signals at 48 kHz");
        const double fs = 48000.0;
        constexpr int N = 4800;

        struct Case { const char* name; std::vector<float> signal; double refSample, refTrue; };
        const Case cases[] = {
            { "fs/4, 45 deg, 1.0",  periodic (N, [&] (int n) { return std::sin (2.0 * kPi * (fs / 4.0) / fs * n + 45.0 * kPi / 180.0); }),
              reference::ktpFs4Phase45Amp1_SamplePeakDb, reference::ktpFs4Phase45Amp1_TruePeakDb },
            { "17.76 kHz, 0.9",     periodic (N, [&] (int n) { return 0.9 * std::sin (2.0 * kPi * 17760.0 / fs * n + 0.3); }),
              reference::ktp17760Hz_SamplePeakDb, reference::ktp17760Hz_TruePeakDb },
            { "9.6 kHz, 0.8",       periodic (N, [&] (int n) { return 0.8 * std::sin (2.0 * kPi * 9600.0 / fs * n + 1.0); }),
              reference::ktp9600Hz_SamplePeakDb, reference::ktp9600Hz_TruePeakDb },
            { "two tones, 0.45+0.45", periodic (N, [&] (int n) { return 0.45 * std::sin (2.0 * kPi * 14400.0 / fs * n + 0.2) + 0.45 * std::sin (2.0 * kPi * 19200.0 / fs * n + 2.0); }),
              reference::ktpTwoTone_SamplePeakDb, reference::ktpTwoTone_TruePeakDb },
        };

        for (auto& c : cases)
        {
            double samplePeakDb = 0.0;
            const double tpDb = steadyStateTruePeakDb (c.signal, fs, &samplePeakDb);
            expectWithinAbsoluteError (samplePeakDb, c.refSample, 1.0e-4, juce::String (c.name) + " sample peak");
            expectWithinAbsoluteError (tpDb, c.refTrue, 0.03, juce::String (c.name) + " true peak (meter " + juce::String (tpDb, 4)
                                                             + ", ideal " + juce::String (c.refTrue, 4) + ")");
        }
    }

    void testNearNyquist()
    {
        begin ("Phase-coherent near-Nyquist regression, 17 positions within half a sample");
        constexpr int period = 960;
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
        {
            double worst = 0.0;
            double referencePhase = 0.0;
            for (int phaseStep = 0; phaseStep <= 16; ++phaseStep)
            {
                const double phase = (double) phaseStep / 32.0;
                // All 22 cosines are +1 at this fractional sample. The exact peak is 0 dBTP.
                const auto x = periodic (period, [=] (int sample)
                {
                    double amplitude = 0.0;
                    for (int bin = 455; bin < 477; ++bin)
                        amplitude += std::cos (2.0 * kPi * bin * ((double) sample - phase) / period);
                    return amplitude / 22.0;
                });
                const auto measured = steadyStateTruePeakDb (x, fs);
                worst = std::min (worst, measured);
                if (phaseStep == 12)
                    referencePhase = measured;   // original -0.985 dB adversarial case
                expect (measured <= 0.02, "near-Nyquist gain at fs=" + juce::String (fs));
            }
            logMessage ("  fs=" + juce::String (fs) + ", phase 0.375: " + juce::String (referencePhase, 4)
                        + " dBTP, sweep min " + juce::String (worst, 4));
            if (fs < 96000.0)
            {
                expect (referencePhase >= -0.25, "original 48 kHz near-Nyquist case");
                expect (worst >= -0.30, "4x near-Nyquist phase sweep");
            }
            else if (fs < 192000.0)
                expect (worst >= -0.65, "2x near-Nyquist phase sweep");
            else
                expectWithinAbsoluteError (referencePhase, -0.985204, 0.001, "192 kHz sample-peak policy");
        }
    }

    void testOtherSampleRates()
    {
        begin ("True peak at 44.1 / 96 / 192 kHz: fs/4 sine at 45 degrees, amplitude 1.0 (sample peak -3.01 dBFS)");
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0 })
        {
            const auto period = periodic (1000, [&] (int n) { return std::sin (2.0 * kPi * 0.25 * n + 45.0 * kPi / 180.0); });
            const double tp = steadyStateTruePeakDb (period, fs);
            expectWithinAbsoluteError (tp, 0.0, 0.1, "fs=" + juce::String (fs));
        }

        // At 192 kHz and above no oversampling is applied: the "true peak" equals the sample peak by design.
        const auto period = periodic (1000, [&] (int n) { return std::sin (2.0 * kPi * 0.25 * n + 45.0 * kPi / 180.0); });
        expectWithinAbsoluteError (steadyStateTruePeakDb (period, 192000.0), -3.0103, 0.001, "fs=192000 (1x)");
    }

    void testSilenceAndStability()
    {
        begin ("Silence gives zero; a loud burst leaves no lasting state");
        TruePeakInterpolator tp;
        tp.prepare (48000.0);
        float peak = 0.0f;
        for (int i = 0; i < 10000; ++i) peak = std::max (peak, tp.process (0.0f).truePeak);
        expectEquals (peak, 0.0f);

        for (int i = 0; i < 100; ++i) tp.process (i % 2 == 0 ? 1.0f : -1.0f);
        peak = 0.0f;
        for (int i = 0; i < 200; ++i) peak = std::max (peak, tp.process (0.0f).truePeak);
        // after the burst has left the 49-tap window nothing remains
        float tail = 0.0f;
        for (int i = 0; i < 100; ++i) tail = std::max (tail, tp.process (0.0f).truePeak);
        expectEquals (tail, 0.0f);
    }
};

static TruePeakTests truePeakTests;
