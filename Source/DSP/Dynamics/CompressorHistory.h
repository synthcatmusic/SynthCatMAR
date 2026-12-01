#pragma once
#include "StereoCompressorCore.h"
#include <atomic>
#include <cstdint>

namespace synthcat::dynamics {
// Single audio writer; fixed sample-time bins, coherent bounded read attempts.
// Output is the module's parallel mix, before the chain's bypass crossfades.
class CompressorHistory {
public:
    static constexpr unsigned capacity = 512;
    struct Bin {
        std::array<float,2> input{}, output{}, gain{1.f,1.f};
    };
    struct Snapshot {
        std::array<Bin,capacity> bins{};
        unsigned count = 0;
        double secondsPerBin = 0.;
        std::uint64_t end = 0;
    };
    void prepare(double rate) noexcept {
        framesPerBin = std::isfinite(rate) && rate >= 8000. && rate <= 384000.
            ? static_cast<unsigned>(std::llround(rate*.010)) : 0;
        reset();
        interval.store(framesPerBin ? framesPerBin/rate : 0.);
    }
    void reset() noexcept {
        pending = {}; filled = 0; first.store(next);
    }
    void push(float l, float r, float outL, float outR, StereoGain g) noexcept {
        if (!framesPerBin) return;
        pending.input[0] = std::max(pending.input[0],peak(l));
        pending.input[1] = std::max(pending.input[1],peak(r));
        pending.output[0] = std::max(pending.output[0],peak(outL));
        pending.output[1] = std::max(pending.output[1],peak(outR));
        pending.gain[0] = std::min(pending.gain[0],gain(g.left));
        pending.gain[1] = std::min(pending.gain[1],gain(g.right));
        if (++filled != framesPerBin) return;
        auto& slot = slots[next%capacity];
        const auto stamp = 2*(next+1);
        slot.stamp.store(stamp-1);
        for (unsigned c=0;c<2;++c) {
            slot.input[c].store(pending.input[c]);
            slot.output[c].store(pending.output[c]);
            slot.gain[c].store(pending.gain[c]);
        }
        slot.stamp.store(stamp);
        published.store(++next);
        pending = {}; filled = 0;
    }
    // reusePrevious is opt-in: dest must be the unmodified snapshot from this
    // same instance (or empty). Published bins are immutable by sequence.
    bool read(Snapshot& dest, bool reusePrevious = false) const noexcept {
        const auto oldCount = dest.count;
        const auto oldEnd = dest.end;
        dest.count = 0;
        const auto start = first.load(), end = published.load();
        const auto begin = std::max(start,end>capacity ? end-capacity : 0);
        const auto seconds = interval.load();
        if (begin>end) return false;
        auto unread = begin;
        if (reusePrevious && oldCount <= capacity && oldCount <= oldEnd
            && dest.secondsPerBin == seconds && oldEnd <= end) {
            const auto oldBegin = oldEnd-oldCount;
            if (begin >= oldBegin && begin < oldEnd) {
                const auto offset = static_cast<unsigned>(begin-oldBegin);
                const auto retained = static_cast<unsigned>(oldEnd-begin);
                if (offset != 0)
                    std::move(dest.bins.begin()+offset, dest.bins.begin()+offset+retained, dest.bins.begin());
                unread = oldEnd;
            }
        }
        for (auto i=unread;i<end;++i) {
            const auto& slot = slots[i%capacity];
            const auto stamp = 2*(i+1);
            if (slot.stamp.load()!=stamp) return false;
            Bin b;
            for (unsigned c=0;c<2;++c) {
                b.input[c]=slot.input[c].load(); b.output[c]=slot.output[c].load(); b.gain[c]=slot.gain[c].load();
            }
            if (slot.stamp.load()!=stamp) return false;
            dest.bins[static_cast<unsigned>(i-begin)] = b;
        }
        if (first.load()!=start || interval.load()!=seconds) return false;
        dest.end=end; dest.secondsPerBin=seconds; dest.count=static_cast<unsigned>(end-begin);
        return true;
    }
private:
    static float peak(float v) noexcept {return std::isfinite(v) ? std::abs(v) : 0.f;}
    static float gain(double v) noexcept {return std::isfinite(v) ? static_cast<float>(std::clamp(v,0.,1.)) : 1.f;}
    struct Slot {
        std::atomic<std::uint64_t> stamp{0};
        std::array<std::atomic<float>,2> input{},output{},gain{};
    };
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free && std::atomic<double>::is_always_lock_free);
    std::array<Slot,capacity> slots{};
    std::atomic<std::uint64_t> first{0},published{0};
    std::atomic<double> interval{0.};
    std::uint64_t next=0;
    unsigned framesPerBin=0,filled=0;
    Bin pending{};
};
} // namespace synthcat::dynamics
