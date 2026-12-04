#pragma once
#include "Source/DSP/EQ/StaticBiquad.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <limits>

namespace synthcat::eq::research {
// Single audio writer, one worker reader. All journal fields are atomic;
// SC ordering brackets each sample with its absolute sequence tag.
// This is an experimental single-lane journal, not production DSP.
template<std::size_t Capacity> class ReplayJournal {
    static_assert(Capacity>0&&sizeof(double)==sizeof(std::uint64_t));
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    struct Cell {std::atomic<std::uint64_t> tag{0},bits{0};};
    std::array<Cell,Capacity> cells{};
    std::atomic<std::uint64_t> end{0},floor{0},epoch{2};
public:
    struct Window {std::uint64_t first=0,last=0,generation=0;};
    bool push(double x) noexcept {
        const auto n=end.load();if(n==std::numeric_limits<std::uint64_t>::max())return false;
        if(!std::isfinite(x))x=0.;
        std::uint64_t bits=0;std::memcpy(&bits,&x,sizeof(x));
        auto& c=cells[n%Capacity];c.tag.store(0);c.bits.store(bits);c.tag.store(n+1);end.store(n+1);return true;
    }
    // Audio owner only; clock remains monotonic. Old worker results become stale.
    void reset() noexcept {epoch.fetch_add(1);floor.store(end.load());epoch.fetch_add(1);}
    std::uint64_t clock() const noexcept{return end.load();}
    std::uint64_t generation() const noexcept{return epoch.load();}
    bool window(std::size_t requested,Window& out) const noexcept {
        const auto g=epoch.load();if(g&1u)return false;
        const auto lo=floor.load(),hi=end.load();if(epoch.load()!=g||lo>hi)return false;
        const auto count=std::min<std::uint64_t>(hi-lo,std::min(requested,Capacity));out={hi-count,hi,g};return true;
    }
    bool read(std::uint64_t n,double& out) const noexcept {
        if(n==std::numeric_limits<std::uint64_t>::max())return false;
        const auto& c=cells[n%Capacity];const auto tag=n+1;
        if(c.tag.load()!=tag)return false;
        const auto bits=c.bits.load();if(c.tag.load()!=tag)return false;
        std::memcpy(&out,&bits,sizeof(out));return true;
    }
};
struct ReplaySeed {Section section{};std::uint64_t next=0,generation=0,revision=0;bool valid=false;};
// Worker owner: replay only the captured interval. Abort on overwrite/reset.
template<std::size_t N> bool buildSeed(const ReplayJournal<N>& journal,typename ReplayJournal<N>::Window w,Coeff coeff,std::uint64_t revision,ReplaySeed& out) noexcept {
    out={};ReplaySeed s;if(!revision||!w.generation||(w.generation&1u)||w.first>w.last||w.last-w.first>N||journal.generation()!=w.generation||w.last>journal.clock()||!s.section.set(coeff))return false;
    for(auto i=w.first;i<w.last;++i){double x;if(!journal.read(i,x))return false;s.section.process(x);}
    if(journal.generation()!=w.generation)return false;
    s.next=w.last;s.generation=w.generation;s.revision=revision;s.valid=true;out=s;return true;
}
// SPSC handoff; one slot, producer retries or discards if occupied. No overwrite
// of an object the consumer may read. Revision validation is at consumption.
class SeedMailbox {
    ReplaySeed slot{};std::atomic<bool> full{false};
public:
    static_assert(std::atomic<bool>::is_always_lock_free);
    bool push(const ReplaySeed& s) noexcept {if(full.load(std::memory_order_acquire))return false;slot=s;full.store(true,std::memory_order_release);return true;}
    bool pop(ReplaySeed& s) noexcept {if(!full.load(std::memory_order_acquire))return false;s=slot;full.store(false,std::memory_order_release);return true;}
};
enum class CatchUp {pending,ready,stale};
// Audio owner only, called at a block boundary before appending further input.
// On ready the caller must adopt at this exact clock or catch up again.
template<std::size_t N> CatchUp catchUp(const ReplayJournal<N>& journal,ReplaySeed& s,std::uint64_t latest,std::size_t budget,std::size_t& work) noexcept {
    work=0;const auto end=journal.clock();
    if(!s.valid||s.revision!=latest||s.generation!=journal.generation()||s.next>end||end-s.next>N){s.valid=false;return CatchUp::stale;}
    while(s.next<end&&work<budget){double x;if(!journal.read(s.next,x)){s.valid=false;return CatchUp::stale;}s.section.process(x);++s.next;++work;}
    return s.next==end?CatchUp::ready:CatchUp::pending;
}
}
