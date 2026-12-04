#pragma once
#include "AsyncStateReplay.h"

namespace synthcat::eq::research {
// Fixed-size block research journal. Audio writer and worker readers use
// one nonblocking ownership attempt per cell. A contended write advances
// the clock but leaves a hole: any replay crossing it must fail closed.
template<std::size_t Lanes,std::size_t Frames,std::size_t Capacity> class BlockReplayJournal {
    static_assert(Lanes>0&&Frames>0&&Capacity>0);
    static_assert(std::atomic<bool>::is_always_lock_free&&std::atomic<std::uint64_t>::is_always_lock_free);
public:
    using Lane=std::array<double,Frames>;
    using Block=std::array<Lane,Lanes>;
    struct Window {std::uint64_t first=0,last=0,generation=0;};
private:
    struct Cell {mutable std::atomic<bool> owned{false};std::uint64_t tag=0;Block samples{};};
    std::array<Cell,Capacity> cells{};
    std::atomic<std::uint64_t> end{0},floor{0},epoch{2};
    static bool acquire(const Cell& c) noexcept {bool expected=false;return c.owned.compare_exchange_strong(expected,true,std::memory_order_acquire,std::memory_order_relaxed);}
    static void release(const Cell& c) noexcept {c.owned.store(false,std::memory_order_release);}
public:
    static constexpr std::size_t laneCount=Lanes,blockFrames=Frames,capacity=Capacity;
    bool push(const Block& in) noexcept {
        const auto n=end.load(std::memory_order_relaxed);
        if(n==std::numeric_limits<std::uint64_t>::max())return false;
        auto& c=cells[n%Capacity];const bool ok=acquire(c);
        if(ok){for(std::size_t l=0;l<Lanes;++l)for(std::size_t i=0;i<Frames;++i)c.samples[l][i]=std::isfinite(in[l][i])?in[l][i]:0.;c.tag=n+1;release(c);}
        end.store(n+1,std::memory_order_release);return ok;
    }
    void reset() noexcept {epoch.fetch_add(1);floor.store(clock());epoch.fetch_add(1);}
    std::uint64_t clock() const noexcept{return end.load(std::memory_order_acquire);}
    std::uint64_t generation() const noexcept{return epoch.load();}
    bool window(std::size_t requested,Window& w)const noexcept {
        const auto g=generation();if(g&1u)return false;
        const auto lo=floor.load(),hi=clock();if(generation()!=g||lo>hi)return false;
        w={hi-std::min<std::uint64_t>(hi-lo,std::min(requested,Capacity)),hi,g};return true;
    }
    // Visitor must be bounded and noexcept, and never retain the reference.
    // Production candidates should use copy/copyLane and process outside ownership.
    template<class Visitor> bool visit(std::uint64_t n,Visitor&& f)const noexcept {
        if(n>=clock()||n<floor.load()||clock()-n>Capacity)return false;
        const auto& c=cells[n%Capacity];if(!acquire(c))return false;
        const bool ok=c.tag==n+1;if(ok)f(c.samples);release(c);return ok;
    }
    bool copy(std::uint64_t n,Block& out)const noexcept {return visit(n,[&](const Block& b)noexcept{out=b;});}
    bool copyLane(std::uint64_t n,std::size_t l,Lane& out)const noexcept {
        return l<Lanes&&visit(n,[&](const Block& b)noexcept{out=b[l];});
    }
};
// One group of lane states from a common window. Worker builds outside the
// audio owner; handoff is a separate ownership concern. No partial adoption.
template<std::size_t Lanes> struct BlockReplayGroup {
    std::array<Section,Lanes> sections{};
    std::array<std::uint64_t,Lanes> next{};
    std::uint64_t generation=0,revision=0;
    std::size_t cursor=0;bool valid=false;
};
template<class Journal> bool buildBlockGroup(const Journal& j,typename Journal::Window w,const std::array<Coeff,Journal::laneCount>& coeff,std::uint64_t revision,BlockReplayGroup<Journal::laneCount>& out) noexcept {
    out={};BlockReplayGroup<Journal::laneCount> g;
    if(!revision||!w.generation||(w.generation&1u)||w.generation!=j.generation()||w.first>w.last||w.last-w.first>Journal::capacity||w.last>j.clock())return false;
    for(std::size_t l=0;l<Journal::laneCount;++l)if(!g.sections[l].set(coeff[l]))return false;
    typename Journal::Block b;
    for(auto n=w.first;n<w.last;++n){if(!j.copy(n,b))return false;for(std::size_t l=0;l<Journal::laneCount;++l)for(double x:b[l])g.sections[l].process(x);}
    if(w.generation!=j.generation())return false;
    g.next.fill(w.last);g.generation=w.generation;g.revision=revision;g.valid=true;out=g;return true;
}
// Audio owner only. Budget is GLOBAL lane-block attempts, not per lane.
// A ready group must be adopted before the writer advances its clock.
template<class Journal> CatchUp catchUpBlockGroup(const Journal& j,BlockReplayGroup<Journal::laneCount>& g,std::uint64_t latest,std::size_t budget,std::size_t& work) noexcept {
    constexpr auto lanes=Journal::laneCount;work=0;const auto end=j.clock();
    if(!g.valid||g.revision!=latest||g.generation!=j.generation()){g.valid=false;return CatchUp::stale;}
    std::size_t pending=0;for(auto n:g.next){if(n>end||end-n>Journal::capacity){g.valid=false;return CatchUp::stale;}if(n<end)++pending;}
    typename Journal::Lane input;
    while(pending&&work<budget){const auto l=g.cursor;g.cursor=(l+1)%lanes;if(g.next[l]==end)continue;
        ++work;if(!j.copyLane(g.next[l],l,input)){g.valid=false;return CatchUp::stale;}
        for(double x:input)g.sections[l].process(x);
        if(++g.next[l]==end)--pending;
    }
    return pending?CatchUp::pending:CatchUp::ready;
}
}
