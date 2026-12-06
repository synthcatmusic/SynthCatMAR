#pragma once
#include "../../DSP/Analysis/InstanceSpectralOverlap.h"

namespace synthcat::gui {
// Message-thread view state; selected IDs are not list indices or host IDs.
// A different local membership never silently inherits a prior selection.
class InstanceManagerModel final {
    using R=dsp::InstanceSpectrumRegistry;
    using O=dsp::InstanceSpectralOverlap;
public:
    enum class Status {off, joining, empty, choosePeer, waiting, unavailable, ready};
    void refresh(unsigned requested,const R::GroupView& view,R::Time now) noexcept {
        if(!requested||!view.member||view.group!=requested||!view.local.id||view.peers.count>R::capacity){
            current={};selected=0;local={};remote={};overlap={};state=requested?Status::joining:Status::off;return;
        }
        if(current.group!=view.group||current.local.id!=view.local.id)selected=0;
        current=view;
        update(now);
    }
    bool select(R::Id id,R::Time now) noexcept {
        if(!id){selected=0;update(now);return true;}
        if(!find(id))return false;
        selected=id;update(now);return true;
    }
    R::Id selection() const noexcept{return selected;}
    Status status() const noexcept{return state;}
    const R::GroupView& membership() const noexcept{return current;}
    const R::Entry& localSpectrum() const noexcept{return local;}
    const R::Entry& remoteSpectrum() const noexcept{return remote;}
    const O::Result& collision() const noexcept{return overlap;}
private:
    static R::Entry fresh(const R::Entry& e,R::Time now) noexcept {
        if(e.fresh&&e.captured<=now&&e.captured>=now-R::freshness)return e;
        R::Entry out;out.id=e.id;out.epoch=e.epoch;return out;
    }
    const R::Entry* find(R::Id id) const noexcept {
        if(!id||id==current.local.id)return nullptr;
        for(unsigned i=0;i<current.peers.count;++i)if(current.peers.entries[i].id==id)return &current.peers.entries[i];
        return nullptr;
    }
    void update(R::Time now) noexcept {
        local=fresh(current.local,now);remote={};overlap={};
        if(!current.member)return;
        const auto* peer=find(selected);
        if(!peer){selected=0;state=current.peers.count?Status::choosePeer:Status::empty;return;}
        remote=fresh(*peer,now);
        if(!local.fresh||!remote.fresh){state=Status::waiting;return;}
        overlap=O::compare(local,remote,now);
        state=overlap.status==O::Status::comparable?Status::ready:Status::unavailable;
    }
    R::GroupView current{};
    R::Id selected=0;
    R::Entry local{},remote{};
    O::Result overlap{};
    Status state=Status::off;
};
}
