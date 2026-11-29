#pragma once

#include "AnalysisDisplay.h"
#include <array>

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

    // Inactive bins and points have no contract and need not be copied. Metadata
    // and active payload are transferred within the mailbox's owned slot.
    inline void copyActiveAnalysisFrame (AnalysisFrame& out, const AnalysisFrame& in) noexcept
    {
        out.endPosition = in.endPosition; out.dropped = in.dropped;
        out.sampleRate = in.sampleRate; out.length = in.length;
        out.window = in.window; out.smoothed = in.smoothed;
        out.valid = in.valid && validAnalysisSize (in.length);
        if (!out.valid)
        {
            out.preStereo = {}; out.postStereo = {};
            out.preScope.count = out.postScope.count = 0;
            return;
        }
        const auto bins = in.length/2+1;
        for (std::size_t ch = 0; ch < in.spectrum.size(); ++ch)
        {
            std::copy_n (in.spectrum[ch].begin(), bins, out.spectrum[ch].begin());
            std::copy_n (in.peak[ch].begin(), bins, out.peak[ch].begin());
        }
        out.preStereo = in.preStereo; out.postStereo = in.postStereo;
        auto copyScope = [](ScopeTrace& dst, const ScopeTrace& src)
        {
            dst.count = std::min (src.count, ScopeTrace::capacity);
            std::copy_n (src.points.begin(), dst.count, dst.points.begin());
        };
        copyScope (out.preScope, in.preScope);
        copyScope (out.postScope, in.postScope);
    }
}
