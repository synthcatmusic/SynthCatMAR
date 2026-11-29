#pragma once

#include "AnalysisCapture.h"
#include "AnalysisCore.h"
#include "AnalysisDisplay.h"
#include "../LockFreeSnapshot.h"
#include <array>
#include <chrono>
#include <system_error>
#include <thread>

namespace synthcat::dsp
{
    struct AnalysisFrame
    {
        static constexpr std::size_t fftSize = 4096, maxFftSize = 32768, maxBins = maxFftSize/2+1;
        // Channel order: pre L, pre R, post L, post R. Only length/2+1 bins are valid.
        std::array<std::array<float, maxBins>, 4> spectrum {}, peak {};
        StereoAnalysis preStereo, postStereo;
        ScopeTrace preScope, postScope;
        std::uint64_t endPosition = 0, dropped = 0;
        double sampleRate = 0.0;
        std::uint32_t length = fftSize;
        AnalysisWindow window = AnalysisWindow::Hann;
        bool valid = false, smoothed = false;
    };

    inline bool validAnalysisSize (std::uint32_t n) noexcept
    { return n >= 1024 && n <= AnalysisFrame::maxFftSize && (n & (n-1)) == 0; }

    // Single-consumer, overlapping contiguous frames. Never join samples across a gap.
    // All large storage belongs on the heap in the processor and in tests.
    class AnalysisAssembler
    {
    public:
        bool prepare (double sampleRate, std::uint32_t size = AnalysisFrame::fftSize, bool smooth = false, AnalysisWindow window = AnalysisWindow::Hann)
        {
            rate = sampleRate;
            // Reserve the largest transform once; later resize operations retain capacity.
            if (!fft.prepare (AnalysisFrame::maxFftSize, rate)) return false;
            return configure (size, smooth, window);
        }

        bool configure (std::uint32_t size, bool smooth, AnalysisWindow window = AnalysisWindow::Hann)
        {
            if (!validAnalysisSize (size) || !fft.prepare (size, rate, window)) return false;
            filled = 0; next = 0; havePosition = false;
            frame.length = size; frame.smoothed = smooth; frame.sampleRate = rate; frame.window = window;
            frame.valid = false; frame.endPosition = 0; frame.dropped = 0;
            averageReady = false; peakReady = false;
            alpha = std::exp (-static_cast<double> (size/2)/(rate*0.15));
            return true;
        }

        void resetPeaks() noexcept { peakReady = false; }

        template <class Publish>
        void push (const AnalysisSample& s, std::uint64_t dropped, Publish publish) noexcept
        {
            if (havePosition && s.position != next)
            {
                filled = 0; averageReady = false; peakReady = false;
                frame.valid = false; frame.dropped = dropped;
                frame.endPosition = s.position;
                publish (frame);
            }
            havePosition = true; next = s.position+1;
            samples[0][filled] = s.preL; samples[1][filled] = s.preR;
            samples[2][filled] = s.postL; samples[3][filled] = s.postR;
            if (++filled != frame.length) return;

            for (std::size_t ch = 0; ch < samples.size(); ++ch)
            {
                fft.analyse (samples[ch].data(), filled);
                const auto& bins = fft.magnitudesDb();
                for (std::size_t k = 0; k < bins.size(); ++k)
                {
                    const auto raw = static_cast<float> (bins[k]);
                    frame.peak[ch][k] = peakReady ? std::max (frame.peak[ch][k], raw) : raw;
                    if (frame.smoothed)
                    {
                        const double power = std::pow (10.0, bins[k]/10.0);
                        auto& avg = average[ch][k];
                        avg = averageReady ? alpha*avg + (1.0-alpha)*power : power;
                        frame.spectrum[ch][k] = static_cast<float> (10.0*std::log10 (std::max (avg, 1.0e-16)));
                    }
                    else frame.spectrum[ch][k] = raw;
                }
            }
            averageReady = peakReady = true;
            frame.preStereo = analyseStereo (samples[0].data(), samples[1].data(), filled);
            frame.postStereo = analyseStereo (samples[2].data(), samples[3].data(), filled);
            makeScopeTrace (frame.preScope, samples[0].data(), samples[1].data(), filled);
            makeScopeTrace (frame.postScope, samples[2].data(), samples[3].data(), filled);
            frame.endPosition = next; frame.dropped = dropped; frame.valid = true;
            publish (frame);
            const auto hop = filled/2;
            for (auto& ch : samples) std::copy (ch.begin()+hop, ch.begin()+filled, ch.begin());
            filled = hop;
        }

    private:
        SpectrumAnalysis fft;
        std::array<std::array<float, AnalysisFrame::maxFftSize>, 4> samples {};
        std::array<std::array<double, AnalysisFrame::maxBins>, 4> average {};
        AnalysisFrame frame;
        std::size_t filled = 0;
        std::uint64_t next = 0;
        double rate = 0.0, alpha = 0.0;
        bool havePosition = false, averageReady = false, peakReady = false;
    };

    // Lifecycle methods require the audio callback to be quiescent. Only the worker
    // writes snapshots while running; only one GUI reader may call readSnapshot.
    class AnalysisWorker
    {
    public:
        static constexpr std::uint32_t smoothBit = 1u << 16, windowShift = 17;
        static AnalysisWindow windowFromConfig (std::uint32_t config) noexcept
        { return static_cast<AnalysisWindow> ((config >> windowShift) & 3u); }
        ~AnalysisWorker() { stop(); }

        bool prepare (double sampleRate)
        {
            stop();
            const auto config = configuration();
            if (!assembler.prepare (sampleRate, config & 0xffffu, (config & smoothBit) != 0, windowFromConfig (config)) || !capture.prepare()) return false;
            running.store (true, std::memory_order_relaxed);
            try { worker = std::thread ([this, config] { run (config); }); }
            catch (const std::system_error&) { running.store (false, std::memory_order_relaxed); return false; }
            ready = true;
            return true;
        }

        void stop() noexcept
        {
            ready = false;
            running.store (false, std::memory_order_release);
            if (worker.joinable()) worker.join();
            invalidate();
        }

        bool requestConfiguration (std::uint32_t size, bool smooth, AnalysisWindow window = AnalysisWindow::Hann) noexcept
        {
            if (!validAnalysisSize (size) || !validAnalysisWindow (window)) return false;
            requested.store (size | (smooth ? smoothBit : 0u) | (static_cast<std::uint32_t> (window) << windowShift), std::memory_order_release);
            return true;
        }
        std::uint32_t configuration() const noexcept { return requested.load (std::memory_order_acquire); }
        void requestPeakReset() noexcept { resets.fetch_add (1, std::memory_order_release); }

        void begin (const float* left, const float* right, std::uint32_t count) noexcept
        { if (ready) capture.begin (left, right, count); }
        void finish (const float* left, const float* right, std::uint32_t count) noexcept
        { if (ready) capture.finish (left, right, count); }
        bool readSnapshot (AnalysisFrame& frame) noexcept { return mailbox.read (frame); }

    private:
        void invalidate() noexcept
        {
            auto& out = mailbox.beginWrite();
            out.valid = false; out.sampleRate = 0.0; out.endPosition = 0; out.dropped = 0;
            const auto config = configuration();
            out.length = config & 0xffffu; out.smoothed = (config & smoothBit) != 0; out.window = windowFromConfig (config);
            mailbox.publish();
        }

        void run (std::uint32_t activeConfig) noexcept
        {
            std::array<AnalysisSample, 512> batch {};
            auto activeReset = resets.load (std::memory_order_acquire);
            while (running.load (std::memory_order_acquire))
            {
                const auto config = configuration();
                if (config != activeConfig)
                {
                    assembler.configure (config & 0xffffu, (config & smoothBit) != 0, windowFromConfig (config));
                    activeConfig = config;
                    invalidate();
                }
                const auto reset = resets.load (std::memory_order_acquire);
                if (reset != activeReset) { assembler.resetPeaks(); activeReset = reset; }
                const auto n = capture.pop (batch.data(), batch.size());
                if (n == 0) { std::this_thread::sleep_for (std::chrono::milliseconds (4)); continue; }
                const auto dropped = capture.droppedSamples();
                for (std::size_t i = 0; i < n; ++i)
                    assembler.push (batch[i], dropped, [this](const AnalysisFrame& frame)
                    { mailbox.beginWrite() = frame; mailbox.publish(); });
            }
        }
        AnalysisCapture capture;
        AnalysisAssembler assembler;
        TripleBuffer<AnalysisFrame> mailbox;
        std::atomic<bool> running { false };
        std::atomic<std::uint32_t> requested { AnalysisFrame::fftSize }, resets { 0 };
        bool ready = false;
        std::thread worker;
    };
}
