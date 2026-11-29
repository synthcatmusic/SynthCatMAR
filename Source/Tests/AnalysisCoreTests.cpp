#include "../DSP/Analysis/AnalysisCore.h"
#include <limits>

namespace
{
    template <class Check>
    void runAnalysisChecks (Check check)
    {
        using namespace synthcat::dsp;
        SpectrumAnalysis fft;
        check (!fft.prepare (1000, 48000), "reject invalid FFT length");
        check (!fft.prepare (1024, 0), "reject invalid sample rate");
        check (!fft.analyse (nullptr, 0), "reject unprepared analysis");
        for (auto n : { 1024u, 2048u, 4096u, 8192u, 16384u, 32768u })
        {
            check (fft.prepare (n, 48000), "prepare FFT");
            std::vector<float> x (n);
            const std::size_t k = n/16;
            for (std::size_t i = 0; i < n; ++i)
                x[i] = static_cast<float> (0.5*std::sin (2.0*SpectrumAnalysis::pi*static_cast<double> (k*i)/n));
            check (fft.analyse (x.data(), n), "analyse bin-centred sine");
            const auto& bins = fft.magnitudesDb();
            check (bins.size() == n/2+1, "one-sided spectrum");
            check (std::abs (bins[k] + 6.020599913) < 1e-5, "Hann coherent gain calibration");
            check (std::distance (bins.begin(), std::max_element (bins.begin(), bins.end())) == static_cast<std::ptrdiff_t> (k), "peak bin");
            check (std::abs (fft.binHz (k) - 3000.0) < 1e-9, "frequency scale");
            std::fill (x.begin(), x.end(), 0.5f);
            fft.analyse (x.data(), n);
            check (std::abs (bins[0] + 6.020599913) < 1e-5, "DC normalization");
            for (std::size_t i = 0; i < n; ++i) x[i] = (i%2 == 0 ? 0.5f : -0.5f);
            fft.analyse (x.data(), n);
            check (std::abs (bins[n/2] + 6.020599913) < 1e-5, "Nyquist normalization");
            std::fill (x.begin(), x.end(), 0.0f);
            x[0] = std::numeric_limits<float>::quiet_NaN();
            fft.analyse (x.data(), n);
            check (std::all_of (bins.begin(), bins.end(), [](double v) { return v == SpectrumAnalysis::floorDb; }), "silence and NaN sanitization");
            check (!fft.analyse (x.data(), n-1), "reject incomplete frame");
        }
        // Independent direct DFT for an off-bin sinusoid, plus amplitude/DC/Nyquist checks.
        for (auto window : { AnalysisWindow::Hann, AnalysisWindow::Hamming,
                             AnalysisWindow::BlackmanHarris, AnalysisWindow::Rectangular })
        {
            for (auto n : { 1024u, 4096u, 32768u })
            {
                check (fft.prepare (n, 44100, window), "prepare selected window");
                std::vector<float> x (n);
                const std::size_t k = n/16;
                for (std::size_t i = 0; i < n; ++i)
                    x[i] = static_cast<float> (0.25*std::sin (2.0*SpectrumAnalysis::pi*static_cast<double> (k*i)/n));
                fft.analyse (x.data(), n);
                check (std::abs (fft.magnitudesDb()[k]+12.041199826) < 1e-5, "window coherent amplitude");
                std::fill (x.begin(), x.end(), 0.25f); fft.analyse (x.data(), n);
                check (std::abs (fft.magnitudesDb()[0]+12.041199826) < 1e-5, "window DC");
                for (std::size_t i = 0; i < n; ++i) x[i] = i%2 == 0 ? 0.25f : -0.25f;
                fft.analyse (x.data(), n);
                check (std::abs (fft.magnitudesDb()[n/2]+12.041199826) < 1e-5, "window Nyquist");
                double sum = 0.0, re = 0.0, im = 0.0;
                for (std::size_t i = 0; i < n; ++i)
                {
                    const double p = 2.0*SpectrumAnalysis::pi*static_cast<double> (i)/n;
                    x[i] = static_cast<float> (0.25*std::sin (p*(static_cast<double> (k)+0.37)));
                    const double c = std::cos (p);
                    const double weight = window == AnalysisWindow::Hann ? (1.0-c)/2.0
                        : window == AnalysisWindow::Hamming ? 0.54-0.46*c
                        : window == AnalysisWindow::BlackmanHarris ? 0.35875-0.48829*c+0.14128*(2*c*c-1)-0.01168*(4*c*c*c-3*c)
                        : 1.0;
                    sum += weight;
                    re += weight*x[i]*std::cos (p*static_cast<double> (k));
                    im -= weight*x[i]*std::sin (p*static_cast<double> (k));
                }
                fft.analyse (x.data(), n);
                const double ref = 20.0*std::log10 (2.0*std::hypot (re, im)/sum);
                check (std::abs (fft.magnitudesDb()[k]-ref) < 1e-7, "off-bin direct DFT reference");
            }
        }
        check (!fft.prepare (1024, 48000, static_cast<AnalysisWindow> (4)), "invalid window rejected");
        const float l[] = {1, -1, 1, -1}, r[] = {-1, 1, -1, 1};
        const float q[] = {1, 1, -1, -1}, zero[] = {0, 0, 0, 0};
        const auto mono = analyseStereo (l, nullptr, 4);
        const auto anti = analyseStereo (l, r, 4);
        const auto uncorrelated = analyseStereo (l, q, 4);
        const auto leftOnly = analyseStereo (l, zero, 4);
        const auto silent = analyseStereo (zero, zero, 4);
        check (mono.correlationValid && mono.correlation == 1.0 && mono.width == 0.0 && mono.balanceDb == 0.0, "mono");
        check (anti.correlationValid && anti.correlation == -1.0 && anti.width == 1.0, "antiphase");
        check (uncorrelated.correlationValid && uncorrelated.correlation == 0.0 && std::abs (uncorrelated.width - std::sqrt (0.5)) < 1e-12, "uncorrelated");
        check (!leftOnly.correlationValid && leftOnly.balanceValid && leftOnly.balanceDb == -120.0, "single active channel");
        check (!silent.correlationValid && !silent.widthValid && !silent.balanceValid, "silence is invalid, not mono");
    }
}

#ifdef SYNTHCAT_PHASE4_STANDALONE
#include <iostream>
int main()
{
    int checks = 0, failures = 0;
    runAnalysisChecks ([&](bool ok, const char* message) { ++checks; if (!ok) { ++failures; std::cerr << message << '\n'; } });
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures != 0;
}
#else
#include "SynthCatTest.h"
class AnalysisCoreTests final : public synthcat::test::SynthCatTest
{
public:
    AnalysisCoreTests() : SynthCatTest ("Phase 4: analysis core") {}
    void runTest() override
    {
        begin ("FFT calibration and stereo analysis");
        runAnalysisChecks ([this](bool ok, const char* message) { expect (ok, message); });
    }
};
static AnalysisCoreTests analysisCoreTests;
#endif
