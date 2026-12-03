#pragma once
#include "../../DSP/EQ/SpectralNodeMapping.h"
#include "FineQVerticalRange.h"
#include <bitset>
#include <algorithm>
#include <cmath>
namespace synthcat::gui::fineq {
// Editor-only command model. No host writes or DSP ownership.
using State=eq::FixedHostControls;
using Selection=std::bitset<eq::slotCount>;
inline constexpr unsigned noSlot=eq::slotCount;
enum class Mode { stationary,dynamic,spectral };
enum class Context { background,curve,node,rangeHandle,ruler,text,outside };
enum class Event { click,doubleClick,drag,wheel,rightClick };
enum class Action { none,select,toggleSelection,rangeSelection,deselect,create,createDynamic,createSpectral,move,rectangle,toggleEnabled,cycleShape,cycleSlope,editValue,menu,adjustQ,adjustGain,adjustRange,linkedGainRange,zoomPan,resetZoom };
struct Modifiers { bool ctrl=false,alt=false,shift=false; };
inline Action resolve(Context c,Event e,Modifiers m,bool hasSelection) noexcept {
    if(c==Context::text||c==Context::outside)return Action::none;
    if(c==Context::ruler)return e==Event::doubleClick?Action::resetZoom:e==Event::drag?Action::zoomPan:Action::none;
    if(e==Event::rightClick)return c==Context::node?Action::menu:Action::none;
    if(c==Context::node||c==Context::rangeHandle){
        if(e==Event::wheel)return m.alt?(m.ctrl?Action::linkedGainRange:Action::adjustRange):m.ctrl?Action::adjustGain:Action::adjustQ;
        if(e==Event::drag)return c==Context::rangeHandle?Action::adjustRange:m.ctrl?Action::adjustQ:Action::move;
        if(e==Event::doubleClick)return Action::editValue;
        if(e==Event::click){if(m.alt&&m.ctrl&&m.shift)return Action::none;if(m.alt&&m.ctrl)return Action::cycleShape;if(m.alt&&m.shift)return Action::cycleSlope;if(m.alt)return Action::toggleEnabled;if(m.ctrl)return Action::toggleSelection;if(m.shift)return Action::rangeSelection;return Action::select;}
        return Action::none;
    }
    if(e==Event::wheel)return Action::none;
    if(e==Event::drag&&c==Context::background)return Action::rectangle;
    if(e==Event::click||e==Event::doubleClick||(e==Event::drag&&c==Context::curve)){
        if(m.alt&&m.ctrl)return Action::none;
        if(m.alt)return m.shift?Action::createSpectral:Action::createDynamic;
        if(e==Event::click&&!m.ctrl&&hasSelection&&c==Context::background)return Action::deselect;
        return Action::create;
    }
    return Action::none;
}
inline Mode mode(const eq::HostBandValues& b) noexcept {return b[eq::dynamic]!=0?Mode::dynamic:Mode::stationary;}
inline Mode mode(const State& s,unsigned i) noexcept {return i<noSlot&&s.nodeModes[i]!=0.f?Mode::spectral:i<noSlot?mode(s.base.bands[i]):Mode::stationary;}
inline bool occupied(const State& s,unsigned i,const eq::HostControls& defaults) noexcept {
    if(i>=noSlot)return false;
    return s.nodeModes[i]!=0.f||s.base.bands[i]!=defaults.bands[i];
}
inline bool occupied(const State& s,unsigned i) noexcept {
    if(i>=noSlot)return false;
    if(s.nodeModes[i]!=0.f)return true;
    for(unsigned f=0;f<eq::fieldCount;++f)if(s.base.bands[i][f]!=eq::hostFields[f].initial)return true;
    return false;
}
inline unsigned freeSlot(const State& s,const Selection& reserved={},const eq::HostControls& defaults=eq::HostControls{}) noexcept {
    for(unsigned i=0;i<noSlot;++i)if(!occupied(s,i,defaults)&&!reserved.test(i))return i;
    return noSlot;
}
inline Selection rangeSelection(const State& s,unsigned a,unsigned b) noexcept {
    Selection result;if(!occupied(s,a)||!occupied(s,b))return result;
    const auto key=[&](unsigned i){return std::pair<float,unsigned>{s.base.bands[i][eq::hz],i};};
    const auto lo=std::min(key(a),key(b)),hi=std::max(key(a),key(b));
    for(unsigned i=0;i<noSlot;++i)if(occupied(s,i)&&key(i)>=lo&&key(i)<=hi)result.set(i);
    return result;
}
struct Node {unsigned slot=noSlot;double x=0,y=0;};
inline unsigned hitTest(const std::array<Node,eq::slotCount>& nodes,double x,double y,double radius,unsigned selected=noSlot) noexcept {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(radius)||radius<0)return noSlot;
    double best=radius*radius;unsigned id=noSlot;
    for(const auto& n:nodes){if(n.slot>=noSlot||!std::isfinite(n.x)||!std::isfinite(n.y))continue;const double dx=x-n.x,dy=y-n.y,d=dx*dx+dy*dy;
        if(d<best||(d==best&&(id==noSlot||n.slot==selected||(id!=selected&&n.slot<id)))){best=d;id=n.slot;}}
    return id;
}
inline eq::SlotShape suggestShape(double x,double y,Mode m) noexcept {
    using S=eq::SlotShape;
    if(x<.12)return y>.85&&m==Mode::stationary?S::lowCut:S::lowShelf;
    if(x>.88)return y>.85&&m==Mode::stationary?S::highCut:S::highShelf;
    return y>.95&&m==Mode::stationary?S::notch:S::bell;
}
inline bool sameState(const State& a,const State& b) noexcept {return a.base==b.base&&a.global==b.global&&a.spectral==b.spectral&&a.nodeModes==b.nodeModes;}
enum class Result { ok,invalid,full,unsupported,stale };
struct Edit { State before{},after{};unsigned slot=noSlot;bool valid=false; };
inline Result validateEdit(const State& state,double rate,unsigned channels) noexcept {
    eq::SpectralNodePlan plan;
    switch(eq::compileSpectralNodes(state,state.nodeModes,rate,channels,plan)){
        case eq::SpectralNodeResult::ok:return Result::ok;
        case eq::SpectralNodeResult::capacity:return Result::full;
        case eq::SpectralNodeResult::unsupported:return Result::unsupported;
        default:return Result::invalid;
    }
}
// Mode switches change only flags. Unsupported settings are rejected, not erased.
inline Result proposeMode(const State& source,unsigned i,Mode m,double rate,unsigned channels,Edit& out) noexcept {
    out.valid=false;
    if(i>=noSlot||!occupied(source,i)||(m!=Mode::stationary&&m!=Mode::dynamic&&m!=Mode::spectral))return Result::invalid;
    Edit next;next.before=source;next.after=source;next.slot=i;
    auto& b=next.after.base.bands[i];
    if(m==Mode::dynamic&&(b[eq::shape]>2.f||source.base.phase==2.f))return Result::unsupported;
    b[eq::dynamic]=m==Mode::dynamic?1.f:0.f;
    next.after.nodeModes[i]=m==Mode::spectral?1.f:0.f;
    const auto result=validateEdit(next.after,rate,channels);if(result!=Result::ok)return result;
    next.valid=true;out=next;return Result::ok;
}
// Legacy regions stay independent; spectral creation uses a free parametric slot.
inline Result proposeCreate(const State& source,Selection reserved,Mode m,double x,double y,double rate,unsigned channels,Edit& out,const eq::HostControls& defaults=eq::HostControls{},double verticalDb=30.) noexcept {
    out.valid=false; // a rejected proposal cannot accidentally commit an earlier edit
    if(!VerticalRange::valid(verticalDb)||(m!=Mode::stationary&&m!=Mode::dynamic&&m!=Mode::spectral)||!std::isfinite(x)||!std::isfinite(y)||x<0||x>1||y<0||y>1||!std::isfinite(rate)||rate<8000||rate>384000)return Result::invalid;
    const unsigned i=freeSlot(source,reserved,defaults);if(i==noSlot)return Result::full;
    Edit next;next.before=source;next.after=source;next.slot=i;
    auto& b=next.after.base.bands[i];const auto sh=suggestShape(x,y,m);
    b[eq::shape]=static_cast<float>(sh);b[eq::enabled]=1.f;b[eq::dynamic]=m==Mode::dynamic?1.f:0.f;
    b[eq::hz]=static_cast<float>(10.*std::exp(x*std::log(std::clamp(rate*.499,20.,30000.)/10.)));
    b[eq::gain]=(sh==eq::SlotShape::lowCut||sh==eq::SlotShape::highCut||sh==eq::SlotShape::notch)?0.f:static_cast<float>(VerticalRange::gain(y,verticalDb));
    next.after.nodeModes[i]=m==Mode::spectral?1.f:0.f;
    const auto result=validateEdit(next.after,rate,channels);if(result!=Result::ok)return result;
    next.valid=true;out=next;return Result::ok;
}
inline Result commit(State& state,const Edit& edit) noexcept {
    if(!edit.valid||edit.slot>=noSlot)return Result::invalid;
    if(!sameState(state,edit.before))return Result::stale;
    state=edit.after;return Result::ok;
}
}
