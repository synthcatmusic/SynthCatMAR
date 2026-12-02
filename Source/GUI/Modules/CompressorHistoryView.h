#pragma once
#include "../../DSP/Dynamics/CompressorHistory.h"

namespace synthcat::gui {
// Message-thread only. Freeze affects the plot, never the audio or live meters.
class CompressorHistoryView {
public:
    using History = dynamics::CompressorHistory;
    bool freeze(const History::Snapshot& latest) noexcept {
        if (!latest.count) return false;
        held = latest; frozen = true; return true;
    }
    void resume() noexcept { frozen = false; }
    bool isFrozen() const noexcept { return frozen; }
    void setSeconds(int value) noexcept { seconds = value==1 || value==2 ? value : 5; }
    int getSeconds() const noexcept { return seconds; }
    const History::Snapshot& display(const History::Snapshot& live) const noexcept { return frozen ? held : live; }
    unsigned spanBins(const History::Snapshot& data) const noexcept {
        if (!std::isfinite(data.secondsPerBin) || data.secondsPerBin<=0.) return 2;
        return static_cast<unsigned>(std::clamp(std::round(seconds/data.secondsPerBin),2.,static_cast<double>(History::capacity)));
    }
private:
    History::Snapshot held{};
    bool frozen=false;
    int seconds=5;
};
} // namespace synthcat::gui
