#pragma once

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

#include <juce_core/juce_core.h>

#include "DSP/LoudnessMeter/LoudnessMeter.h"
#include "DSP/TruePeakMeter/TruePeakInterpolator.h"
#include "TestUtils.h"

/** EBU Tech 3341 (Table 1, test cases 1-23) and EBU Tech 3342 (Table 1, cases 1-6) as executable checks.

    The same `verify*` functions are used on
      (a) signals REGENERATED here from the written specification (these tests run everywhere), and
      (b) the OFFICIAL EBU WAV files, when SYNTHCAT_EBU_TEST_DIR points at them (EbuOfficialFilesTests.cpp).
    Expected values and tolerances are copied from the documents (Tech 3341-2023 / Tech 3342-2023). */
namespace synthcat::test::ebu
{
    struct Audio
    {
        double fs = 48000.0;
        std::vector<float> left, right;
        int size() const { return (int) left.size(); }
    };

    struct Check
    {
        juce::String what;
        bool ok = false;
        juce::String detail;
    };

    // ------------------------------------------------------------------------------------------ synthesis
    inline void appendSilence (Audio& a, double seconds)
    {
        const int n = (int) std::lround (seconds * a.fs);
        a.left.insert (a.left.end(), (size_t) n, 0.0f);
        a.right.insert (a.right.end(), (size_t) n, 0.0f);
    }

    /** Stereo sine, same signal in both channels, peak level in dBFS. */
    inline void appendTone (Audio& a, double seconds, double peakDb, double freq = 1000.0)
    {
        const int n = (int) std::lround (seconds * a.fs);
        const double amp = std::pow (10.0, peakDb / 20.0);
        for (int i = 0; i < n; ++i)
        {
            const auto v = (float) (amp * std::sin (2.0 * kPi * freq * (double) i / a.fs));
            a.left.push_back (v);
            a.right.push_back (v);
        }
    }

    inline Audio makeAudio (double fs = 48000.0) { Audio a; a.fs = fs; return a; }

    // Tech 3341 cases that are single files made of tones (1-5, 9, 11, 12, 14)
    inline Audio generate3341 (int c)
    {
        auto a = makeAudio();
        switch (c)
        {
            case 1: appendTone (a, 20.0, -23.0); break;
            case 2: appendTone (a, 20.0, -33.0); break;
            case 3: appendTone (a, 10.0, -36.0); appendTone (a, 60.0, -23.0); appendTone (a, 10.0, -36.0); break;
            case 4: appendTone (a, 10.0, -72.0); appendTone (a, 10.0, -36.0); appendTone (a, 60.0, -23.0);
                    appendTone (a, 10.0, -36.0); appendTone (a, 10.0, -72.0); break;
            case 5: appendTone (a, 20.0, -26.0); appendTone (a, 20.1, -20.0); appendTone (a, 20.0, -26.0); break;
            case 9: for (int r = 0; r < 5; ++r) { appendTone (a, 1.34, -20.0); appendTone (a, 1.66, -30.0); } break;
            case 11: for (int i = 0; i < 20; ++i) { appendSilence (a, i * 0.15); appendTone (a, 3.0, -38.0 + i); appendSilence (a, 3.0 - i * 0.15); } break;
            case 12: for (int r = 0; r < 25; ++r) { appendTone (a, 0.18, -20.0); appendTone (a, 0.22, -30.0); } break;
            case 14: for (int i = 0; i < 20; ++i) { appendSilence (a, i * 0.020); appendTone (a, 0.400, -38.0 + i); appendSilence (a, 0.400 - i * 0.020); } break;
            default: jassertfalse;
        }
        return a;
    }

    inline Audio generate3341Case10 (int i)      // file-based, one file per i = 0..19
    {
        auto a = makeAudio();
        appendSilence (a, i * 0.15); appendTone (a, 3.0, -23.0); appendSilence (a, 1.0);
        return a;
    }

    inline Audio generate3341Case13 (int i)
    {
        auto a = makeAudio();
        appendSilence (a, i * 0.020); appendTone (a, 0.400, -23.0); appendSilence (a, 1.0);
        return a;
    }

    // Tech 3342 cases 1-4 (the two authentic programmes 5 and 6 only exist as official files)
    inline Audio generate3342 (int c)
    {
        auto a = makeAudio();
        switch (c)
        {
            case 1: appendTone (a, 20.0, -20.0); appendTone (a, 20.0, -30.0); break;
            case 2: appendTone (a, 20.0, -20.0); appendTone (a, 20.0, -15.0); break;
            case 3: appendTone (a, 20.0, -40.0); appendTone (a, 20.0, -20.0); break;
            case 4: for (double db : { -50.0, -35.0, -20.0, -35.0, -50.0 }) appendTone (a, 20.0, db); break;
            default: jassertfalse;
        }
        return a;
    }

    // ------------------------------------------------------------------------------------------ measurement
    struct Series
    {
        std::vector<double> momentary, shortTerm;      // one value per 10 ms slice; NaN until the window is filled
        double integrated = -1000.0, lra = -1000.0, maxMomentary = -1000.0, maxShortTerm = -1000.0;
        double endMomentary = -1000.0, endShortTerm = -1000.0;
        bool integratedValid = false, lraValid = false;
    };

    inline Series measure (const Audio& a, int channels = 2)
    {
        synthcat::dsp::LoudnessMeter lm;
        lm.prepare (a.fs, channels);
        const int slice = lm.getSliceLength();

        Series s;
        const double nan = std::nan ("");
        for (int pos = 0; pos + slice <= a.size(); pos += slice)
        {
            const float* ch[2] = { a.left.data() + pos, a.right.data() + pos };
            lm.process (ch, slice);
            const auto& r = lm.readings();
            s.momentary.push_back (r.momentaryValid ? r.momentaryLufs : nan);
            s.shortTerm.push_back (r.shortTermValid ? r.shortTermLufs : nan);
        }
        const auto& r = lm.readings();
        s.integrated = r.integratedLufs;  s.integratedValid = r.integratedValid;
        s.lra = r.loudnessRangeLu;        s.lraValid = r.rangeValid;
        s.maxMomentary = r.momentaryMaxLufs;  s.maxShortTerm = r.shortTermMaxLufs;
        s.endMomentary = r.momentaryLufs;     s.endShortTerm = r.shortTermLufs;
        return s;
    }

    // ------------------------------------------------------------------------------------------ checks
    inline Check near (const juce::String& what, double value, double expected, double minus, double plus)
    {
        const bool ok = std::isfinite (value) && value >= expected - minus && value <= expected + plus;
        return { what, ok, juce::String (value, 3) + " (expected " + juce::String (expected, 1) + " -" + juce::String (minus, 1)
                                                     + "/+" + juce::String (plus, 1) + ")" };
    }
    inline Check near (const juce::String& what, double value, double expected, double tol) { return near (what, value, expected, tol, tol); }

    inline double maxOver (const std::vector<double>& v, double fromSeconds, double toSeconds)
    {
        double m = -1.0e9;
        for (size_t k = 0; k < v.size(); ++k)
        {
            const double t = (double) (k + 1) * 0.01;                 // time at the end of slice k
            if (t > fromSeconds - 1.0e-9 && t <= toSeconds + 1.0e-9 && std::isfinite (v[k]))
                m = std::max (m, v[k]);
        }
        return m;
    }

    /** Tech 3341 cases 1-5, 9, 11, 12, 14. */
    inline std::vector<Check> verify3341 (int c, const Audio& a)
    {
        const auto s = measure (a);
        std::vector<Check> out;
        const auto addTrio = [&] (double expected)
        {
            out.push_back (near ("M", s.endMomentary, expected, 0.1));
            out.push_back (near ("S", s.endShortTerm, expected, 0.1));
            out.push_back (near ("I", s.integrated, expected, 0.1));
        };

        switch (c)
        {
            case 1: addTrio (-23.0); break;
            case 2: addTrio (-33.0); break;
            case 3: case 4: case 5: out.push_back (near ("I", s.integrated, -23.0, 0.1)); break;
            case 9:     // S = -23.0 +-0.1, constant after 3 s
            {
                double lo = 1.0e9, hi = -1.0e9;
                for (size_t k = 300; k < s.shortTerm.size(); ++k) { lo = std::min (lo, s.shortTerm[k]); hi = std::max (hi, s.shortTerm[k]); }
                out.push_back (near ("S min after 3 s", lo, -23.0, 0.1));
                out.push_back (near ("S max after 3 s", hi, -23.0, 0.1));
                break;
            }
            case 12:    // M = -23.0 +-0.1, constant after 1 s
            {
                double lo = 1.0e9, hi = -1.0e9;
                for (size_t k = 100; k < s.momentary.size(); ++k) { lo = std::min (lo, s.momentary[k]); hi = std::max (hi, s.momentary[k]); }
                out.push_back (near ("M min after 1 s", lo, -23.0, 0.1));
                out.push_back (near ("M max after 1 s", hi, -23.0, 0.1));
                break;
            }
            case 11:    // 20 successive max S values -38 ... -19
                for (int i = 0; i < 20; ++i)
                    out.push_back (near ("max S #" + juce::String (i), maxOver (s.shortTerm, 6.0 * i, 6.0 * (i + 1)), -38.0 + i, 0.1));
                break;
            case 14:    // 20 successive max M values -38 ... -19
                for (int i = 0; i < 20; ++i)
                    out.push_back (near ("max M #" + juce::String (i), maxOver (s.momentary, 0.8 * i, 0.8 * (i + 1)), -38.0 + i, 0.1));
                break;
            default: jassertfalse;
        }
        return out;
    }

    inline std::vector<Check> verify3341Case10 (const Audio& a)   // Max S = -23.0 +-0.1 for each file
    {
        return { near ("max S", measure (a).maxShortTerm, -23.0, 0.1) };
    }

    inline std::vector<Check> verify3341Case13 (const Audio& a)   // Max M = -23.0 +-0.1 for each file
    {
        return { near ("max M", measure (a).maxMomentary, -23.0, 0.1) };
    }

    /** Tech 3342 tone cases 1-4: LRA = 10, 5, 20, 15 LU +-1. */
    inline std::vector<Check> verify3342 (int c, const Audio& a)
    {
        static const double expected[] = { 0.0, 10.0, 5.0, 20.0, 15.0 };   // index = case number
        std::vector<Check> out;
        out.push_back (near ("LRA", measure (a).lra, expected[c], 1.0));

        Audio twice = a;
        twice.left.insert (twice.left.end(), a.left.begin(), a.left.end());
        twice.right.insert (twice.right.end(), a.right.begin(), a.right.end());
        out.push_back (near ("LRA (signal repeated)", measure (twice).lra, expected[c], 1.0));
        return out;
    }

    /** The same original WAV is used for Tech 3341 case 7 or 8 and Tech 3342 case 5 or 6. */
    inline std::vector<Check> verifyOriginalProgramme (const Audio& a, double expectedLra)
    {
        // Feed a complete programme (or two consecutive copies) without resetting the meter.
        const auto measureProgramme = [&a] (int repetitions, double silence)
        {
            synthcat::dsp::LoudnessMeter meter;
            meter.prepare (a.fs, 2);
            const auto zeros = std::vector<float> ((size_t) std::lround (silence * a.fs), 0.0f);
            const float* padding[] { zeros.data(), zeros.data() };
            meter.process (padding, (int) zeros.size());
            const float* channels[] { a.left.data(), a.right.data() };
            for (int rep = 0; rep < repetitions; ++rep)
                meter.process (channels, a.size());
            return meter.readings();
        };

        return { near ("integrated", measureProgramme (1, 0.0).integratedLufs, -23.0, 0.1),
                 near ("integrated (programme repeated)", measureProgramme (2, 0.0).integratedLufs, -23.0, 0.1),
                 near ("LRA (with 1.5 s leading silence)", measureProgramme (1, 1.5).loudnessRangeLu, expectedLra, 1.0),
                 near ("LRA (programme repeated after 1.5 s leading silence)",
                       measureProgramme (2, 1.5).loudnessRangeLu, expectedLra, 1.0) };
    }


    inline double measureTruePeakDb (const Audio& a)
    {
        synthcat::dsp::TruePeakInterpolator tp[2];
        tp[0].prepare (a.fs);
        tp[1].prepare (a.fs);
        float peak = 0.0f;
        const int flush = 128;
        for (int i = 0; i < a.size() + flush; ++i)
        {
            const float l = i < a.size() ? a.left[(size_t) i] : 0.0f;
            const float r = i < a.size() ? a.right[(size_t) i] : 0.0f;
            peak = std::max ({ peak, tp[0].process (l).truePeak, tp[1].process (r).truePeak });
        }
        return peak > 0.0f ? 20.0 * std::log10 ((double) peak) : -1000.0;
    }

    inline Audio generateSineWithPhase (double amplitude, double freq, double phaseDeg, double seconds = 0.5, double fs = 48000.0)
    {
        Audio a = makeAudio (fs);
        const int n = (int) std::lround (seconds * fs);
        const int fade = (int) std::lround (0.010 * fs);
        for (int i = 0; i < n; ++i)
        {
            double env = 1.0;
            if (i < fade)          env = 0.5 - 0.5 * std::cos (kPi * (double) i / fade);
            if (i >= n - fade)     env = 0.5 - 0.5 * std::cos (kPi * (double) (n - 1 - i) / fade);
            const auto v = (float) (env * amplitude * std::sin (2.0 * kPi * freq * (double) i / fs + phaseDeg * kPi / 180.0));
            a.left.push_back (v);
            a.right.push_back (v);
        }
        return a;
    }

    /** Tech 3341 cases 15-19: expected max true peak -6.0 / -6.0 / -6.0 / -6.0 / +3.0 dBTP, +0.2/-0.4. */
    inline Audio generateTruePeakCase (int c, double fs = 48000.0)
    {
        switch (c)
        {
            case 15: return generateSineWithPhase (0.50, fs / 4.0, 0.0, 0.5, fs);
            case 16: return generateSineWithPhase (0.50, fs / 4.0, 45.0, 0.5, fs);
            case 17: return generateSineWithPhase (0.50, fs / 6.0, 60.0, 0.5, fs);
            case 18: return generateSineWithPhase (0.50, fs / 8.0, 67.5, 0.5, fs);
            case 19: return generateSineWithPhase (1.41, fs / 4.0, 45.0, 0.5, fs);
            default: jassertfalse; return makeAudio();
        }
    }

    inline Check verifyTruePeakCase (int c, const Audio& a)
    {
        const double expected = c == 19 ? 3.0 : (c >= 20 ? 0.0 : -6.0);
        return near ("true peak", measureTruePeakDb (a), expected, 0.4, 0.2);
    }

    // ---- cases 20-23 (regenerated): an fs/6 tone (0.5) containing ONE period of an fs/4 sine (1.0), synthesised at
    // 4*fs, low-pass filtered and decimated with a 0..3 sample offset. The EBU file construction is only described in words,
    // so this is our reading of it. The ground truth is the peak of the filtered 4*fs signal itself, which does not depend on
    // the meter under test: decimating at offset k hides that peak between samples differently for k = 0..3.
    inline std::vector<double> kaiserLowpass (int taps, double cutoffCyclesPerSample, double beta)
    {
        const auto i0 = [] (double x) { double s = 1.0, t = 1.0; for (int k = 1; k < 60; ++k) { t *= (x * x / 4.0) / ((double) k * k); s += t; } return s; };
        std::vector<double> h ((size_t) taps);
        const double c = 0.5 * (taps - 1);
        double sum = 0.0;
        for (int m = 0; m < taps; ++m)
        {
            const double t = m - c;
            const double sinc = std::abs (t) < 1.0e-12 ? 2.0 * cutoffCyclesPerSample : std::sin (2.0 * kPi * cutoffCyclesPerSample * t) / (kPi * t);
            const double r = 2.0 * m / (taps - 1) - 1.0;
            h[(size_t) m] = sinc * i0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0 (beta);
            sum += h[(size_t) m];
        }
        for (auto& v : h) v /= sum;
        return h;
    }

    inline Audio generateTruePeakCase20to23 (int offset, double& groundTruthDb)
    {
        const double fs = 48000.0, fs4 = 4.0 * fs;
        const double f1 = fs / 6.0, f2 = fs / 4.0;
        const int n = (int) std::lround (0.2 * fs4);
        std::vector<double> x ((size_t) n, 0.0);

        const int period = (int) std::lround (fs4 / f2);                 // 16 samples at 192 kHz
        const int start = (int) std::lround (0.5 * n / 24.0) * 24;      // multiple of 24: a zero crossing of the fs/6 tone at 192 kHz
        for (int i = 0; i < n; ++i)
        {
            if (i < start)                  x[(size_t) i] = 0.5 * std::sin (2.0 * kPi * f1 * i / fs4);
            else if (i < start + period)    x[(size_t) i] = 1.0 * std::sin (2.0 * kPi * f2 * (i - start) / fs4);
            else                            x[(size_t) i] = 0.5 * std::sin (2.0 * kPi * f1 * (i - start - period) / fs4);
        }

        // low-pass at 22 kHz (anti-aliasing for the decimation), then taper with 5 ms fades
        const auto h = kaiserLowpass (255, 22000.0 / fs4, 9.0);
        const int delay = (int) (h.size() / 2);
        std::vector<double> y ((size_t) n, 0.0);
        for (int i = 0; i < n; ++i)
        {
            double acc = 0.0;
            for (int k = 0; k < (int) h.size(); ++k)
            {
                const int j = i + delay - k;
                if (j >= 0 && j < n) acc += h[(size_t) k] * x[(size_t) j];
            }
            const int fade = (int) std::lround (0.005 * fs4);
            double env = 1.0;
            if (i < fade) env = 0.5 - 0.5 * std::cos (kPi * i / fade);
            if (i >= n - fade) env = 0.5 - 0.5 * std::cos (kPi * (n - 1 - i) / fade);
            y[(size_t) i] = acc * env;
        }

        double peak = 0.0;
        for (int i = n / 4; i < 3 * n / 4; ++i) peak = std::max (peak, std::abs (y[(size_t) i]));
        groundTruthDb = 20.0 * std::log10 (peak);

        Audio a = makeAudio();
        for (int i = offset; i < n; i += 4)
        {
            a.left.push_back ((float) y[(size_t) i]);
            a.right.push_back ((float) y[(size_t) i]);
        }
        return a;
    }
}
