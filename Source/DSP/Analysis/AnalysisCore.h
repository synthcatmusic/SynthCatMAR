#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace synthcat::dsp
{
    inline double analysisSample (float x) noexcept { return std::isfinite (x) ? x : 0.0; }

    struct StereoAnalysis
    {
        double correlation = 0.0, width = 0.0, balanceDb = 0.0;
        bool correlationValid = false, widthValid = false, balanceValid = false;
    };

    // Width is sqrt(side power / (mid power + side power)), not a gain control.
    // Balance is right minus left in dB. A silent channel is reported as +/-120 dB.
    inline StereoAnalysis analyseStereo (const float* left, const float* right, std::size_t count) noexcept
    {
        StereoAnalysis result;
        if (left == nullptr || count == 0) return result;
        double ll = 0.0, rr = 0.0, lr = 0.0, mm = 0.0, ss = 0.0;
        for (std::size_t i = 0; i < count; ++i)
        {
            const double l = analysisSample (left[i]);
            const double r = right != nullptr ? analysisSample (right[i]) : l;
            ll += l*l; rr += r*r; lr += l*r;
            const double m = (l+r)*0.5, s = (l-r)*0.5;
            mm += m*m; ss += s*s;
        }
        if (ll > 0.0 && rr > 0.0)
        {
            result.correlation = std::clamp (lr / std::sqrt (ll*rr), -1.0, 1.0);
            result.correlationValid = true;
        }
        if (mm + ss > 0.0)
        {
            result.width = std::sqrt (ss / (mm+ss));
            result.widthValid = true;
            result.balanceDb = ll == 0.0 ? 120.0 : rr == 0.0 ? -120.0
                : std::clamp (10.0 * std::log10 (rr/ll), -120.0, 120.0);
            result.balanceValid = true;
        }
        return result;
    }

    enum class AnalysisWindow : std::uint32_t { Hann = 0, Hamming = 1, BlackmanHarris = 2, Rectangular = 3 };

    inline bool validAnalysisWindow (AnalysisWindow type) noexcept
    { return static_cast<std::uint32_t> (type) <= 3u; }

    inline const char* analysisWindowName (AnalysisWindow type) noexcept
    {
        switch (type)
        {
            case AnalysisWindow::Hann: return "Hann";
            case AnalysisWindow::Hamming: return "Hamming";
            case AnalysisWindow::BlackmanHarris: return "Blackman-Harris";
            case AnalysisWindow::Rectangular: return "Rectangular";
        }
        return "Unknown";
    }

    // Single-consumer FFT workspace. Prepare and analyse off the audio callback.
    // Output is one-sided peak-amplitude dBFS, not power density or band loudness.
    class SpectrumAnalysis
    {
    public:
        static constexpr double floorDb = -160.0;
        static constexpr double pi = 3.1415926535897932384626433832795;

        bool prepare (std::size_t size, double sampleRate, AnalysisWindow type = AnalysisWindow::Hann)
        {
            if (size < 1024 || size > 32768 || (size & (size-1)) != 0
                || !std::isfinite (sampleRate) || sampleRate <= 0.0 || !validAnalysisWindow (type)) return false;
            window.resize (size); workspace.resize (size); roots.resize (size/2);
            bins.resize (size/2+1); bitReverse.resize (size);
            bitReverse[0] = 0;
            for (std::size_t i = 1; i < size; ++i)
                bitReverse[i] = (bitReverse[i/2] >> 1) | ((i & 1u) ? size/2 : 0u);
            double sum = 0.0;
            for (std::size_t i = 0; i < size; ++i)
            {
                const double phase = 2.0*pi*static_cast<double> (i)/static_cast<double> (size);
                switch (type)
                {
                    case AnalysisWindow::Hann: window[i] = 0.5 - 0.5*std::cos (phase); break;
                    case AnalysisWindow::Hamming: window[i] = 0.54 - 0.46*std::cos (phase); break;
                    case AnalysisWindow::BlackmanHarris:
                        window[i] = 0.35875 - 0.48829*std::cos (phase)
                            + 0.14128*std::cos (2.0*phase) - 0.01168*std::cos (3.0*phase); break;
                    case AnalysisWindow::Rectangular: window[i] = 1.0; break;
                }
                sum += window[i];
            }
            for (std::size_t i = 0; i < size/2; ++i)
                roots[i] = std::polar (1.0, -2.0*pi*static_cast<double> (i)/static_cast<double> (size));
            coherentSum = sum; rate = sampleRate; n = size;
            std::fill (bins.begin(), bins.end(), floorDb);
            return true;
        }

        bool analyse (const float* samples, std::size_t count) noexcept
        {
            if (n == 0 || samples == nullptr || count != n) return false;
            // Window and permute in one pass. The butterfly order is unchanged.
            for (std::size_t i = 0; i < n; ++i)
            {
                const auto k = bitReverse[i];
                workspace[i] = analysisSample (samples[k])*window[k];
            }
            for (std::size_t len = 2; len <= n; len *= 2)
                for (std::size_t i = 0; i < n; i += len)
                    for (std::size_t j = 0; j < len/2; ++j)
                    {
                        const auto a = workspace[i+j];
                        const auto b = workspace[i+j+len/2] * roots[j*(n/len)];
                        workspace[i+j] = a+b; workspace[i+j+len/2] = a-b;
                    }
            for (std::size_t k = 0; k <= n/2; ++k)
            {
                const double gain = (k == 0 || k == n/2) ? 1.0 : 2.0;
                const double amplitude = gain * std::abs (workspace[k]) / coherentSum;
                bins[k] = 20.0 * std::log10 (std::max (amplitude, 1.0e-8));
            }
            return true;
        }

        const std::vector<double>& magnitudesDb() const noexcept { return bins; }
        double binHz (std::size_t k) const noexcept { return n != 0 ? rate*static_cast<double> (k)/static_cast<double> (n) : 0.0; }
        std::size_t size() const noexcept { return n; }

    private:
        std::size_t n = 0;
        double rate = 0.0, coherentSum = 1.0;
        std::vector<double> window, bins;
        std::vector<std::size_t> bitReverse;
        std::vector<std::complex<double>> workspace, roots;
    };
}
