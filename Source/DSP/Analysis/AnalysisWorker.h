#pragma once

#include "AnalysisCapture.h"
#include "AnalysisCore.h"
#include "../LockFreeSnapshot.h"
#include <array>
#include <chrono>
#include <system_error>
#include <thread>

namespace synthcat::dsp
{
    struct AnalysisFrame
    {
        static constexpr std::size_t fftSize = 4096, binCount = fftSize/2+1;
        // Channel order: pre L, pre R, post L, post R.
        std::array<std::array<float, binCount>, 4> spectrum {};
        StereoAnalysis preStereo, postStereo;
        std::uint64_t endPosition = 0, dropped = 0;
        double sampleRate = 0.0;
        bool valid = false;
    };

    // Single-consumer, overlapping contiguous frames. Never join samples across a gap.
    class AnalysisAssembler
    {
    public:
        bool prepare (double sampleRate)
        {
            rate = sampleRate; filled = 0; next = 0; havePosition = false;
            return fft.prepare (AnalysisFrame::fftSize, rate);
        }

        template <class Publish>
        void push (const AnalysisSample& s, std::uint64_t dropped, Publish publish) noexcept
        {
            if (havePosition && s.position != next)
            {
                filled = 0;
                frame.valid = false; frame.dropped = dropped; frame.sampleRate = rate;
                frame.endPosition = s.position;
                publish (frame);
            }
            havePosition = true; next = s.position+1;
            samples[0][filled] = s.preL; samples[1][filled] = s.preR;
            samples[2][filled] = s.postL; samples[3][filled] = s.postR;
            if (++filled != AnalysisFrame::fftSize) return;

            for (std::size_t ch = 0; ch < samples.size(); ++ch)
            {
                fft.analyse (samples[ch].data(), filled);
                const auto& bins = fft.magnitudesDb();
                std::transform (bins.begin(), bins.end(), frame.spectrum[ch].begin(),
                                [](double x) { return static_cast<float> (x); });
            }
            frame.preStereo = analyseStereo (samples[0].data(), samples[1].data(), filled);
            frame.postStereo = analyseStereo (samples[2].data(), samples[3].data(), filled);
            frame.endPosition = next; frame.dropped = dropped; frame.sampleRate = rate; frame.valid = true;
            publish (frame);
            constexpr auto hop = AnalysisFrame::fftSize/2;
            for (auto& ch : samples) std::copy (ch.begin()+hop, ch.end(), ch.begin());
            filled = hop;
        }

    private:
        SpectrumAnalysis fft;
        std::array<std::array<float, AnalysisFrame::fftSize>, 4> samples {};
        AnalysisFrame frame;
        std::size_t filled = 0;
        std::uint64_t next = 0;
        double rate = 0.0;
        bool havePosition = false;
    };

    // Lifecycle methods require the audio callback to be quiescent. Only the worker
    // writes snapshots while running; only one GUI reader may call readSnapshot.
    class AnalysisWorker
    {
    public:
        ~AnalysisWorker() { stop(); }

        bool prepare (double sampleRate)
        {
            stop();
            if (!assembler.prepare (sampleRate) || !capture.prepare()) return false;
            running.store (true, std::memory_order_relaxed);
            try { worker = std::thread ([this] { run(); }); }
            catch (const std::system_error&) { running.store (false, std::memory_order_relaxed); return false; }
            ready = true;
            return true;
        }

        void stop() noexcept
        {
            ready = false;
            running.store (false, std::memory_order_release);
            if (worker.joinable()) worker.join();
            auto& out = mailbox.beginWrite(); out = AnalysisFrame {}; mailbox.publish();
        }

        void begin (const float* left, const float* right, std::uint32_t count) noexcept
        { if (ready) capture.begin (left, right, count); }
        void finish (const float* left, const float* right, std::uint32_t count) noexcept
        { if (ready) capture.finish (left, right, count); }
        bool readSnapshot (AnalysisFrame& frame) noexcept { return mailbox.read (frame); }

    private:
        void run() noexcept
        {
            std::array<AnalysisSample, 512> batch {};
            while (running.load (std::memory_order_acquire))
            {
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
        bool ready = false;
        std::thread worker;
    };
}
