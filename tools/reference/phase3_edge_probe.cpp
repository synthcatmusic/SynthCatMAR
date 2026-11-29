#include "LoudnessMeter/LoudnessHistogram.h"
#include "TruePeakMeter/TruePeakInterpolator.h"
#include "Metering/LoudnessHistory.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <thread>

using namespace synthcat::dsp;

double energy(double lufs)
{
    return std::pow(10.0, (lufs - LoudnessHistogram::kLufsOffset) / 10.0);
}

void testGate()
{
    LoudnessHistogram histogram;
    histogram.prepare();
    const double quiet = -30.006;
    const double exactThreshold = -30.0055;
    const double strongEnergy = 101.0 * energy(exactThreshold + 10.0) - 100.0 * energy(quiet);
    const double strong = LoudnessHistogram::kLufsOffset + 10.0 * std::log10(strongEnergy);
    for (int block = 0; block < 100; ++block)
        histogram.add(quiet, energy(quiet));
    histogram.add(strong, strongEnergy);
    const auto measured = histogram.gatedMean(10.0);
    std::cout << "integrated gate threshold=" << measured.thresholdLufs
              << ", selected blocks=" << measured.blocks << ", histogram=" << measured.loudnessLufs
              << ", exact=" << strong << ", error=" << measured.loudnessLufs - strong << '\n';

    histogram.reset();
    histogram.add(60.0, energy(60.0));
    std::cout << "+60 LUFS input block: result valid=" << histogram.gatedMean(10.0).valid << '\n';
}

template <typename Signal>
void measurePeak(const char* label, double rate, int period, Signal signal)
{
    TruePeakInterpolator interpolator;
    interpolator.prepare(rate);
    float measured = 0.0f, sampled = 0.0f;
    double reference = 0.0;
    for (int frame = -512; frame < period; ++frame)
    {
        const float sample = static_cast<float>(signal(frame));
        const auto output = interpolator.process(sample);
        if (frame >= 0)
        {
            measured = std::max(measured, output.truePeak);
            sampled = std::max(sampled, std::abs(sample));
        }
    }
    for (int i = 0; i < 128 * period; ++i)
        reference = std::max(reference, std::abs(signal(i / 128.0)));
    std::cout << label << " [" << rate << " Hz, " << interpolator.getFactor() << "x]: sample="
              << 20.0 * std::log10(sampled) << ", measured=" << 20.0 * std::log10(measured)
              << ", dense=" << 20.0 * std::log10(reference) << ", error="
              << 20.0 * std::log10(measured / reference) << " dB\n";
}

void stressHistory()
{
    LoudnessHistory history;
    std::array<LoudnessHistory::Point, LoudnessHistory::kCapacity> snapshot {};
    std::atomic<bool> stop { false };
    for (int point = 0; point < LoudnessHistory::kCapacity; ++point)
        history.push(static_cast<float>(point), static_cast<float>(point), static_cast<float>(point));

    // This intentionally accelerates the writer to demonstrate the absence of a coherent snapshot guarantee.
    std::thread writer([&] {
        int point = LoudnessHistory::kCapacity;
        while (!stop.load(std::memory_order_relaxed))
        {
            const auto value = static_cast<float>(point++);
            history.push(value, value, value);
        }
    });

    int inconsistentCopies = 0;
    constexpr int copies = 1000;
    for (int copy = 0; copy < copies; ++copy)
    {
        const int count = history.copyLatest(snapshot.data(), static_cast<int>(snapshot.size()));
        float previous = -1.0f;
        for (int point = 0; point < count; ++point)
        {
            const auto& value = snapshot[static_cast<size_t>(point)];
            if (value.momentary != value.shortTerm || value.shortTerm != value.truePeak || value.momentary < previous)
            {
                ++inconsistentCopies;
                break;
            }
            previous = value.momentary;
        }
    }
    stop.store(true, std::memory_order_relaxed);
    writer.join();
    std::cout << "accelerated history writer: " << inconsistentCopies << "/" << copies
              << " copies contained a mixed or reordered point (schedule-dependent)\n";
}

int main()
{
    constexpr double pi = 3.14159265358979323846;
    std::cout << std::fixed << std::setprecision(6);
    testGate();
    stressHistory();
    for (double rate : {48000.0, 96000.0, 192000.0})
        measurePeak("Fs/4, phase 45 deg", rate, 4, [&](double t) { return std::sin(pi * t / 2.0 + pi / 4.0); });
    for (int firstBin : {100, 345, 455})
        measurePeak("phase-coherent 22-tone waveform, period 960", 48000.0, 960, [&](double t)
        {
            double total = 0.0;
            for (int bin = firstBin; bin < firstBin + 22; ++bin)
                total += std::cos(2.0 * pi * bin * (t - 0.375) / 960.0);
            return total / 22.0;
        });
}
