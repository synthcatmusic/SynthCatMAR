#pragma once
#include "BlockStateReplay.h"

namespace synthcat::eq::research {
// Single audio owner. Accept arbitrary planar fragments and publish complete
// journal blocks only. A partial block is never visible to the worker.
// Adoption is permitted only at a journal block boundary, not a host boundary.
template<class Journal> class BlockReplayAdapter {
    Journal& journal;
    typename Journal::Block staging{};
    std::size_t used=0;
public:
    explicit BlockReplayAdapter(Journal& j) noexcept:journal(j){}
    std::size_t framesToBoundary() const noexcept{return Journal::blockFrames-used;}
    bool atBoundary() const noexcept{return used==0;}
    void reset() noexcept{used=0;journal.reset();}
    // Valid planar arrays of at least n elements, caller-owned. No heap/locks
    // beyond the journal's one ownership attempt per completed block.
    bool append(const double* const* p,std::size_t n,std::size_t& dropped) noexcept {
        dropped=0;if(!n)return true;if(!p)return false;
        for(std::size_t l=0;l<Journal::laneCount;++l)if(!p[l])return false;
        for(std::size_t off=0;off<n;){const auto k=std::min(n-off,framesToBoundary());
            for(std::size_t l=0;l<Journal::laneCount;++l)std::copy_n(p[l]+off,k,staging[l].data()+used);
            used+=k;off+=k;
            if(used==Journal::blockFrames){if(!journal.push(staging))++dropped;used=0;}
        }return true;
    }
};
// One worker producer, one audio consumer. Bounded complete-group copy;
// do not overwrite unread state. Producer may retry or discard when full.
template<std::size_t Lanes> class BlockGroupMailbox {
    BlockReplayGroup<Lanes> slot{};
    std::atomic<bool> full{false};
public:
    bool push(const BlockReplayGroup<Lanes>& g) noexcept {
        if(!g.valid||full.load(std::memory_order_acquire))return false;
        slot=g;full.store(true,std::memory_order_release);return true;
    }
    bool pop(BlockReplayGroup<Lanes>& g) noexcept {
        if(!full.load(std::memory_order_acquire))return false;
        g=slot;full.store(false,std::memory_order_release);return true;
    }
};
// Catch-up only at actual sample alignment boundaries. A ready group must be
// consumed at that boundary, before any more input is appended.
template<class Journal> CatchUp catchUpAtBoundary(const Journal& j,const BlockReplayAdapter<Journal>& a,BlockReplayGroup<Journal::laneCount>& g,std::uint64_t revision,std::size_t budget,std::size_t& work) noexcept {
    work=0;
    if(!g.valid||g.generation!=j.generation()||g.revision!=revision){g.valid=false;return CatchUp::stale;}
    if(!a.atBoundary())return CatchUp::pending;
    return catchUpBlockGroup(j,g,revision,budget,work);
}
}
