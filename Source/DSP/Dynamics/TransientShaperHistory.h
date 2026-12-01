#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace synthcat::dynamics {
// Single processing writer. Sample extrema across both channels are module input and mixed output;
// signed gain is the internal wet gain, all before chain bypass transitions.
class TransientShaperHistory {
public:
    static constexpr unsigned capacity=512;
    using Bin=std::array<float,6>;
    struct Snapshot {std::array<Bin,capacity> bins{};unsigned count=0;double secondsPerBin=0.;std::uint64_t end=0;};
    void prepare(double rate) noexcept {
        framesPerBin=std::isfinite(rate)&&rate>=8000.&&rate<=384000.?static_cast<unsigned>(std::llround(rate*.010)):0;
        reset();interval.store(framesPerBin?framesPerBin/rate:0.);
    }
    void reset() noexcept {pending={};filled=0;first.store(next);}
    void push(float l,float r,float outL,float outR,double gainDb) noexcept {
        if(!framesPerBin)return;
        l=finite(l);r=finite(r);outL=finite(outL);outR=finite(outR);
        const float db=std::isfinite(gainDb)?static_cast<float>(std::clamp(gainDb,-24.,24.)):0.f;
        const Bin values{std::min(l,r),std::max(l,r),std::min(outL,outR),std::max(outL,outR),db,db};
        if(!filled)pending=values;
        else for(unsigned k=0;k<6;k+=2){pending[k]=std::min(pending[k],values[k]);pending[k+1]=std::max(pending[k+1],values[k+1]);}
        if(++filled!=framesPerBin)return;
        auto& s=slots[next%capacity];const auto stamp=2*(next+1);
        s.stamp.store(stamp-1);
        for(unsigned k=0;k<6;++k)s.values[k].store(pending[k]);
        s.stamp.store(stamp);published.store(++next);pending={};filled=0;
    }
    // Reuse only an unmodified successful snapshot from this history instance.
    bool read(Snapshot& dest,bool reusePrevious=false) const noexcept {
        const auto oldCount=dest.count;const auto oldEnd=dest.end;dest.count=0;
        const auto start=first.load(),end=published.load();
        const auto begin=std::max(start,end>capacity?end-capacity:0);const auto seconds=interval.load();
        if(begin>end)return false;
        auto unread=begin;
        if(reusePrevious&&oldCount<=capacity&&oldCount<=oldEnd&&dest.secondsPerBin==seconds&&oldEnd<=end){
            const auto oldBegin=oldEnd-oldCount;
            if(begin>=oldBegin&&begin<oldEnd){
                const auto offset=static_cast<unsigned>(begin-oldBegin),retained=static_cast<unsigned>(oldEnd-begin);
                if(offset)std::move(dest.bins.begin()+offset,dest.bins.begin()+offset+retained,dest.bins.begin());
                unread=oldEnd;
            }
        }
        for(auto i=unread;i<end;++i){
            const auto& s=slots[i%capacity];const auto stamp=2*(i+1);
            if(s.stamp.load()!=stamp)return false;
            Bin b{};for(unsigned k=0;k<6;++k)b[k]=s.values[k].load();
            if(s.stamp.load()!=stamp)return false;
            dest.bins[static_cast<unsigned>(i-begin)]=b;
        }
        if(first.load()!=start||interval.load()!=seconds)return false;
        dest.end=end;dest.secondsPerBin=seconds;dest.count=static_cast<unsigned>(end-begin);return true;
    }
private:
    static float finite(float v) noexcept {return std::isfinite(v)?v:0.f;}
    struct Slot {std::atomic<std::uint64_t> stamp{0};std::array<std::atomic<float>,6> values{};};
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free&&std::atomic<float>::is_always_lock_free&&std::atomic<double>::is_always_lock_free);
    std::array<Slot,capacity> slots{};
    std::atomic<std::uint64_t> first{0},published{0};std::atomic<double> interval{0.};
    std::uint64_t next=0;unsigned framesPerBin=0,filled=0;Bin pending{};
};
} // namespace synthcat::dynamics
