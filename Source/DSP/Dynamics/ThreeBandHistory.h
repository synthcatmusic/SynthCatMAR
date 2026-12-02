#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <limits>

namespace synthcat::dynamics {
// Single processing owner, multiple bounded readers. No locks, allocations or retries.
// Each bin covers 10 ms of module time (rounded to a whole sample).
// Per band: peak input, peak mixed output (makeup/mix/audition), max internal GR.
// Linear amplitudes and gain-reduction ratio (0..1, smaller = more reduction).
// Before global wet, raw/local/chain bypass; not measurements of audible master output.
class ThreeBandHistory {
public:
    static constexpr unsigned capacity=512;
    struct Band { float inputPeak=0.f,outputPeak=0.f,minGain=1.f; };
    using Bin=std::array<Band,3>;
    struct Latest { Bin bin{};std::uint64_t end=0;double secondsPerBin=0.; };
    struct Snapshot { std::array<Bin,capacity> bins{};unsigned count=0;std::uint64_t end=0;double secondsPerBin=0.; };
    void prepare(double rate) noexcept {
        epoch.fetch_add(1); framesPerBin=std::isfinite(rate)&&rate>=44100.&&rate<=192000.?static_cast<unsigned>(std::llround(rate*.010)):0;
        clear();interval.store(framesPerBin?framesPerBin/rate:0.);epoch.fetch_add(1);
    }
    void reset() noexcept {epoch.fetch_add(1);clear();epoch.fetch_add(1);}
    void push(const std::array<double,3>& l,const std::array<double,3>& r,
              const std::array<double,3>& gl,const std::array<double,3>& gr,
              const std::array<double,3>& minGain) noexcept {
        if(!framesPerBin)return;
        for(unsigned k=0;k<3;++k){auto& b=pending[k];
            b.inputPeak=std::max(b.inputPeak,peak(l[k],r[k]));
            b.outputPeak=std::max(b.outputPeak,peak(l[k]*gl[k],r[k]*gr[k]));
            const float g=std::isfinite(minGain[k])?static_cast<float>(std::clamp(minGain[k],0.,1.)):1.f;
            b.minGain=std::min(b.minGain,g);
        }
        if(++filled!=framesPerBin)return;
        auto& slot=slots[next%capacity];const auto stamp=2*(next+1);
        slot.stamp.store(stamp-1);
        for(unsigned k=0;k<3;++k){slot.values[3*k].store(pending[k].inputPeak);slot.values[3*k+1].store(pending[k].outputPeak);slot.values[3*k+2].store(pending[k].minGain);}
        slot.stamp.store(stamp);published.store(++next);pending={};filled=0;
    }
    bool readLatest(Latest& out) const noexcept {
        out={};const auto e=epoch.load();if(e&1u)return false;
        const auto start=first.load(),end=published.load();const auto seconds=interval.load();Bin b{};
        if(end<=start||!readBin(end-1,b)||epoch.load()!=e)return false;
        out={b,end,seconds};return true;
    }
    // reusePrevious: caller owns an unmodified successful snapshot from this history.
    // Published sequence numbers never repeat across reset/prepare; epoch rejects
    // reads concurrent with either operation. A failed read clears count.
    bool read(Snapshot& out,bool reusePrevious=false) const noexcept {
        const auto oldCount=out.count;const auto oldEnd=out.end;
        out.count=0;const auto e=epoch.load();if(e&1u)return false;
        const auto start=first.load(),end=published.load();const auto seconds=interval.load();
        const auto begin=std::max(start,end>capacity?end-capacity:0);
        if(begin>=end)return false;
        auto unread=begin;
        if(reusePrevious&&oldCount<=capacity&&oldCount<=oldEnd&&oldEnd<=end&&out.secondsPerBin==seconds){
            const auto oldBegin=oldEnd-oldCount;
            if(begin>=oldBegin&&begin<oldEnd){
                const auto offset=static_cast<unsigned>(begin-oldBegin),retained=static_cast<unsigned>(oldEnd-begin);
                if(offset)std::move(out.bins.begin()+offset,out.bins.begin()+offset+retained,out.bins.begin());
                unread=oldEnd;
            }
        }
        for(auto i=unread;i<end;++i)if(!readBin(i,out.bins[static_cast<unsigned>(i-begin)]))return false;
        if(epoch.load()!=e)return false;
        out.count=static_cast<unsigned>(end-begin);out.end=end;out.secondsPerBin=seconds;return true;
    }
private:
    static float peak(double l,double r)noexcept {
        const auto a=std::isfinite(l)?std::abs(l):0.,b=std::isfinite(r)?std::abs(r):0.;
        return static_cast<float>(std::min(std::max(a,b),double(std::numeric_limits<float>::max())));
    }
    void clear()noexcept{pending={};filled=0;first.store(next);}
    bool readBin(std::uint64_t i,Bin& out)const noexcept {
        const auto& slot=slots[i%capacity];const auto stamp=2*(i+1);
        if(slot.stamp.load()!=stamp)return false;
        for(unsigned k=0;k<3;++k)out[k]={slot.values[3*k].load(),slot.values[3*k+1].load(),slot.values[3*k+2].load()};
        return slot.stamp.load()==stamp;
    }
    struct Slot {std::atomic<std::uint64_t> stamp{0};std::array<std::atomic<float>,9> values{};};
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free&&std::atomic<float>::is_always_lock_free&&std::atomic<double>::is_always_lock_free);
    std::array<Slot,capacity> slots{};
    std::atomic<std::uint64_t> epoch{0},first{0},published{0};std::atomic<double> interval{0.};
    std::uint64_t next=0;unsigned framesPerBin=0,filled=0;Bin pending{};
};
} // namespace synthcat::dynamics
