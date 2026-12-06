#pragma once

#include "AnalysisCapture.h"
#include "AnalysisCore.h"
#include "AnalysisFrame.h"
#include "InstanceSpectrumPublisher.h"
#include "../EQ/MatchCaptureBridge.h"
#include <new>
#include "../LockFreeSnapshot.h"
#include <array>
#include <chrono>
#include <system_error>
#include <thread>

namespace synthcat::dsp
{
    // Large windows benefit from twice the publication cadence. Preserve
    // existing small-window behavior and bound additional worker cost to 2x.
    inline constexpr std::uint32_t analysisHop (std::uint32_t size) noexcept
    { return size >= 8192u ? size/4u : size/2u; }
    inline constexpr unsigned analysisOverlapPercent (std::uint32_t size) noexcept
    { return size >= 8192u ? 75u : 50u; }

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
            alpha = std::exp (-static_cast<double> (analysisHop (size))/(rate*0.15));
            return true;
        }

        void resetPeaks() noexcept { peakReady = false; }
        const auto& rawPostSpectrum() const noexcept {return rawPost;}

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
                    if(ch>=2)rawPost[ch-2][k]=raw;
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
            const auto hop = analysisHop (frame.length);
            for (auto& ch : samples) std::copy (ch.begin()+hop, ch.begin()+filled, ch.begin());
            filled -= hop;
        }

    private:
        SpectrumAnalysis fft;
        std::array<std::array<float, AnalysisFrame::maxFftSize>, 4> samples {};
        std::array<std::array<double, AnalysisFrame::maxBins>, 4> average {};
        AnalysisFrame frame;
        std::array<std::array<float, AnalysisFrame::maxBins>,2> rawPost{};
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

        bool prepare (double sampleRate, bool enableMatch = false)
        {
            stop();
            const auto config = configuration();
            try
            {
                if (!assembler.prepare (sampleRate, config & 0xffffu, (config & smoothBit) != 0, windowFromConfig (config)) || !capture.prepare()) return false;
                if (enableMatch)
                {
                    try { match.prepare (sampleRate); }
                    catch (const std::bad_alloc&) { match.disable(); }
                }
                running.store (true, std::memory_order_relaxed);
                worker = std::thread ([this, config] { run (config); });
            }
            catch (const std::bad_alloc&) { running.store (false, std::memory_order_relaxed); match.disable(); match.reset(); return false; }
            catch (const std::system_error&) { running.store (false, std::memory_order_relaxed); match.disable(); match.reset(); return false; }
            ready = true;
            return true;
        }

        void stop() noexcept
        {
            ready = false;
            match.disable();
            running.store (false, std::memory_order_release);
            if (worker.joinable()) worker.join();
            instancePublication.reset();
            match.reset();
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

        void begin (const float* left, const float* right, std::uint32_t count, bool offline = false) noexcept
        { if (ready) capture.begin (left, right, count, instancePublication.tagForBlock(offline)); }
        // Control/message thread only. No editor lifetime dependency.
        void requestInstanceSharing(bool enable) noexcept {instancePublication.requestSharing(enable);}
        bool instanceSharingRequested() const noexcept {return instancePublication.sharingRequested();}
        InstanceSpectrumRegistry::Id instanceIdentity() const noexcept {return instancePublication.identity();}
        InstanceSpectrumRegistry::Snapshot readInstancePeers(){return instancePublication.peers();}
        bool requestInstanceGroup(unsigned group) noexcept {return instancePublication.requestGroup(group);}
        unsigned requestedInstanceGroup() const noexcept {return instancePublication.requestedGroup();}
        InstanceSpectrumRegistry::GroupView readInstanceGroup(){return instancePublication.groupView();}
        void finish (const float* left, const float* right, std::uint32_t count) noexcept
        { if (ready) capture.finish (left, right, count); }
        bool readSnapshot (AnalysisFrame& frame) noexcept { return mailbox.readWith (frame, copyActiveAnalysisFrame); }
        std::uint64_t droppedSamples() const noexcept { return capture.droppedSamples(); }

        using MatchCapture = synthcat::eq::match::CaptureBridge;
        std::uint64_t requestMatchCapture (MatchCapture::Slot slot, MatchCapture::Input input, unsigned seconds) noexcept { return match.request(slot,input,seconds); }
        void cancelMatchCapture() noexcept { match.cancel(); }
        bool matchCaptureRequested() const noexcept { return match.requested(); }
        std::uint64_t matchCaptureCommand() const noexcept { return match.currentCommand(); }
        bool readMatchCapture (MatchCapture::Snapshot& snapshot) noexcept { return match.readSnapshot(snapshot); }
        void captureMatchInput (const float* l,const float* r,const float* auxL,const float* auxR,std::uint32_t count,
                                bool offline,bool playing,std::optional<std::int64_t> position) noexcept
        { if (ready) match.audio(l,r,auxL,auxR,count,offline,playing,position); }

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
                instancePublication.service();
                const auto config = configuration();
                if (config != activeConfig)
                {
                    assembler.configure (config & 0xffffu, (config & smoothBit) != 0, windowFromConfig (config));
                    activeConfig = config;
                    instancePublication.gap();
                    invalidate();
                }
                const auto reset = resets.load (std::memory_order_acquire);
                if (reset != activeReset) { assembler.resetPeaks(); activeReset = reset; }
                const bool matchBacklog = match.service();
                const auto n = capture.pop (batch.data(), batch.size());
                if (n == 0) { if (!matchBacklog) std::this_thread::sleep_for (std::chrono::milliseconds (4)); continue; }
                const auto dropped = capture.droppedSamples();
                for (std::size_t i = 0; i < n; ++i)
                {
                    instancePublication.observe(batch[i].instanceTag,batch[i].position);
                    assembler.push (batch[i], dropped, [this](const AnalysisFrame& frame)
                    {
                        copyActiveAnalysisFrame (mailbox.beginWrite(), frame); mailbox.publish();
                        if(!frame.valid)instancePublication.gap();
                        else instancePublication.frame(assembler.rawPostSpectrum()[0].data(),assembler.rawPostSpectrum()[1].data(),
                            frame.length,frame.sampleRate,frame.endPosition,InstanceSpectrumRegistry::Clock::now());
                    });
                }
            }
        }
        InstanceSpectrumPublisher instancePublication{instanceSpectrumRegistry()};
        AnalysisCapture capture;
        MatchCapture match;
        AnalysisAssembler assembler;
        TripleBuffer<AnalysisFrame> mailbox;
        std::atomic<bool> running { false };
        std::atomic<std::uint32_t> requested { AnalysisFrame::fftSize }, resets { 0 };
        bool ready = false;
        std::thread worker;
    };
}
