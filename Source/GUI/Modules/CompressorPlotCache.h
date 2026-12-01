#pragma once
#include "../../DSP/Dynamics/CompressorHistory.h"

namespace synthcat::gui {
// Message-thread only; one cache per processor, keyed by immutable bin sequence.
// Same float dB formula and display clamp as the uncached JUCE plot.
class CompressorPlotCache {
public:
    using History = dynamics::CompressorHistory;
    const std::array<float,3>& values(const History::Snapshot& s,unsigned i) noexcept {
        const auto sequence = s.end-s.count+i+1;
        auto& entry = entries[sequence%History::capacity];
        if (entry.sequence!=sequence) {
            const auto& b = s.bins[i];
            entry.fraction = {fraction(std::max(b.input[0],b.input[1]),60.f),
                              fraction(std::max(b.output[0],b.output[1]),60.f),
                              fraction(std::min(b.gain[0],b.gain[1]),24.f)};
            entry.sequence=sequence;
        }
        return entry.fraction;
    }
private:
    static float fraction(float v,float scale) noexcept {
        const float db=v>0.f?std::max(-240.f,static_cast<float>(std::log10(v))*20.f):-240.f;
        return std::clamp(-db/scale,0.f,1.f);
    }
    struct Entry { std::uint64_t sequence=0; std::array<float,3> fraction{}; };
    std::array<Entry,History::capacity> entries{};
};
} // namespace synthcat::gui
