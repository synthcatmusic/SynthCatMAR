#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace synthcat::dsp
{
    // One audio writer, arbitrary read-only consumers. 5 ms peak bins, not
    // raw audio; real master peaks and separately labelled wet telemetry. All slot accesses are atomic, and seq_cst
    // stamps reject a slot if it was overwritten while being read.
    class LimiterHistory final
    {
    public:
        static constexpr unsigned capacity=2048;
        struct Bin
        {
            float inputPeak=0.f,outputPeak=0.f,limiterGain=1.f,guardGain=1.f,totalGain=1.f;
            float wetOutputPeak=0.f,ceilingMin=1.f,ceilingMax=0.f,lastTotalGain=1.f;
            unsigned flags=0;
        };
        struct Snapshot
        {
            std::array<Bin,capacity> bins{};
            unsigned count=0;
            double secondsPerBin=0.;
            std::uint64_t end=0;
        };
        void prepare(double rate) noexcept
        {
            framesPerBin=std::isfinite(rate)&&rate>=44100.&&rate<=192000.
                ?static_cast<unsigned>(std::llround(rate*.005)):0;
            reset();
            interval.store(framesPerBin?framesPerBin/rate:0.);
        }
        // Writer only. No slot clearing, no reuse of sequence identifiers.
        void reset() noexcept
        {
            pending={};filled=0;
            first.store(next);
        }
        void push(float input,float output,double limiter,double guard,double total,
                  float wetOutput=-1.f,float ceiling=1.f,unsigned flags=1u) noexcept
        {
            if(framesPerBin==0)return;
            pending.inputPeak=std::max(pending.inputPeak,peak(input));
            pending.outputPeak=std::max(pending.outputPeak,peak(output));
            pending.limiterGain=std::min(pending.limiterGain,gain(limiter));
            pending.guardGain=std::min(pending.guardGain,gain(guard));
            pending.totalGain=std::min(pending.totalGain,gain(total));
            pending.wetOutputPeak=std::max(pending.wetOutputPeak,peak(wetOutput<0.f?output:wetOutput));
            const float cap=gain(ceiling);
            pending.ceilingMin=std::min(pending.ceilingMin,cap);
            pending.ceilingMax=std::max(pending.ceilingMax,cap);
            pending.lastTotalGain=gain(total);
            pending.flags|=flags;
            if(++filled!=framesPerBin)return;
            auto& s=slots[next%capacity];
            const auto stamp=2*(next+1);
            s.stamp.store(stamp-1);
            s.in.store(pending.inputPeak);s.out.store(pending.outputPeak);
            s.lim.store(pending.limiterGain);s.guard.store(pending.guardGain);s.total.store(pending.totalGain);
            s.wet.store(pending.wetOutputPeak);s.cmin.store(pending.ceilingMin);
            s.cmax.store(pending.ceilingMax);s.last.store(pending.lastTotalGain);s.flags.store(pending.flags);
            s.stamp.store(stamp);
            published.store(++next);
            pending={};filled=0;
        }
        // Bounded single attempt. On contention return false and invalidate
        // destination; the GUI may keep its previous coherent snapshot.
        // Reuse requires an unmodified successful snapshot from this history instance.
        bool read(Snapshot& dest, bool reusePrevious=false) const noexcept
        {
            const auto oldCount=dest.count;
            const auto oldEnd=dest.end;
            dest.count=0;
            const auto start=first.load();
            const auto end=published.load();
            const auto begin=std::max(start,end>capacity?end-capacity:0);
            if(begin>end)return false;
            const double seconds=interval.load();
            auto unread=begin;
            if(reusePrevious && oldCount<=capacity && oldCount<=oldEnd
               && dest.secondsPerBin==seconds && oldEnd<=end)
            {
                const auto oldBegin=oldEnd-oldCount;
                if(begin>=oldBegin && begin<oldEnd)
                {
                    const auto offset=static_cast<unsigned>(begin-oldBegin);
                    const auto retained=static_cast<unsigned>(oldEnd-begin);
                    if(offset!=0)
                        std::move(dest.bins.begin()+offset,dest.bins.begin()+offset+retained,dest.bins.begin());
                    unread=oldEnd;
                }
            }
            for(auto i=unread;i<end;++i)
            {
                const auto& s=slots[i%capacity];
                const auto stamp=2*(i+1);
                if(s.stamp.load()!=stamp)return false;
                const Bin b{s.in.load(),s.out.load(),s.lim.load(),s.guard.load(),s.total.load(),
                            s.wet.load(),s.cmin.load(),s.cmax.load(),s.last.load(),s.flags.load()};
                if(s.stamp.load()!=stamp)return false;
                dest.bins[static_cast<unsigned>(i-begin)]=b;
            }
            if(first.load()!=start||interval.load()!=seconds)return false;
            dest.secondsPerBin=seconds;dest.end=end;dest.count=static_cast<unsigned>(end-begin);
            return true;
        }
    private:
        static float peak(float x) noexcept{return std::isfinite(x)?std::abs(x):0.f;}
        static float gain(double x) noexcept{return std::isfinite(x)?static_cast<float>(std::clamp(x,0.,1.)):0.f;}
        struct Slot
        {
            std::atomic<std::uint64_t> stamp{0};
            std::atomic<float> in{0},out{0},lim{1},guard{1},total{1};
            std::atomic<float> wet{0},cmin{1},cmax{0},last{1};
            std::atomic<unsigned> flags{0};
        };
        static_assert(std::atomic<std::uint64_t>::is_always_lock_free&&
                      std::atomic<float>::is_always_lock_free&&
                      std::atomic<double>::is_always_lock_free&&std::atomic<unsigned>::is_always_lock_free,
                      "History requires lock-free atomics");
        std::array<Slot,capacity> slots{};
        std::atomic<std::uint64_t> first{0},published{0};
        std::atomic<double> interval{0.};
        std::uint64_t next=0;
        unsigned framesPerBin=0,filled=0;
        Bin pending{};
    };
}
