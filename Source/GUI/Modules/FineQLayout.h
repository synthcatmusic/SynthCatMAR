#pragma once
#include <algorithm>
namespace synthcat::gui::fineq {
// Editor-only geometry. No DSP or parameter state; dimensions are logical pixels.
struct LayoutRect {
    int x=0,y=0,w=0,h=0;
    int right() const noexcept {return x+w;}
    int bottom() const noexcept {return y+h;}
    bool empty() const noexcept {return w==0||h==0;}
    LayoutRect top(int n) noexcept {n=std::clamp(n,0,h);LayoutRect r{x,y,w,n};y+=n;h-=n;return r;}
    LayoutRect bottomRow(int n) noexcept {n=std::clamp(n,0,h);h-=n;return {x,y+h,w,n};}
    LayoutRect rightColumn(int n) noexcept {n=std::clamp(n,0,w);w-=n;return {x+w,y,n,h};}
    LayoutRect inset(int a,int b) const noexcept {const int dx=std::min(w,std::max(0,2*a)),dy=std::min(h,std::max(0,2*b));return {x+dx/2,y+dy/2,w-dx,h-dy};}
};
struct GraphFirstLayout {
    LayoutRect header,presets,tools,advanced,footer,bandSelect,bandValues,graph,inspector;
};
inline GraphFirstLayout graphFirstLayout(int width,int height,bool showInspector,bool dockBand=true) noexcept {
    GraphFirstLayout l;
    auto area=LayoutRect{0,0,std::max(0,width),std::max(0,height)}.inset(10,10);
    l.header=area.top(27);l.presets=area.top(25);l.tools=area.top(25);
    l.advanced=l.tools.rightColumn(std::min(88,l.tools.w/4));
    l.footer=area.bottomRow(35);
    if(dockBand){auto band=area.bottomRow(66);l.bandSelect=band.top(26);band.top(12);l.bandValues=band;}
    if(showInspector){l.inspector=area.rightColumn(std::min(285,area.w/2));area.rightColumn(6);}
    l.graph=area.inset(32,8);l.graph.bottomRow(14); // frequency ruler below plot
    return l;
}
inline constexpr int islandHeight=144;
// Only an active graph-band drag can fade the island. Half-open bounds
// match JUCE's pointer hit testing; hover and unrelated gestures stay opaque.
inline constexpr float islandDragOpacity=0.22f;
inline float bandIslandOpacity(LayoutRect island,bool bandHeld,float x,float y) noexcept {
    return bandHeld&&!island.empty()&&x>=island.x&&x<island.right()&&y>=island.y&&y<island.bottom()
        ?islandDragOpacity:1.f;
}
struct IslandControlsLayout {
    LayoutRect header,band,enabled,mode,shape;
    LayoutRect frequencyLabel,gainLabel,qLabel,rangeLabel,orderLabel;
    LayoutRect frequency,gain,q,range,order;
};
inline IslandControlsLayout islandControlsLayout(LayoutRect island,bool hasGain,bool hasRange,bool hasOrder=false) noexcept {
    IslandControlsLayout l;
    if(island.empty())return l;
    auto area=island.inset(8,4);
    l.header=area.top(16);
    auto selectors=area.top(24);
    const int width=selectors.w;
    const auto left=[](LayoutRect& r,int w){w=std::clamp(w,0,r.w);LayoutRect a{r.x,r.y,w,r.h};r.x+=w;r.w-=w;return a;};
    l.band=left(selectors,width*22/100).inset(1,1);
    l.enabled=left(selectors,width*20/100).inset(1,1);
    l.mode=left(selectors,width*28/100).inset(1,1);
    l.shape=selectors.inset(1,1);
    area.top(3);auto labels=area.top(14);
    const int count=2+int(hasGain)+int(hasRange)+int(hasOrder),cell=area.w/count;
    auto take=[&](LayoutRect& label,LayoutRect& control,bool last){label=left(labels,last?labels.w:cell);control=left(area,last?area.w:cell).inset(2,1);};
    take(l.frequencyLabel,l.frequency,false);
    if(hasGain)take(l.gainLabel,l.gain,false);
    take(l.qLabel,l.q,!hasRange&&!hasOrder);
    if(hasOrder)take(l.orderLabel,l.order,!hasRange);
    if(hasRange)take(l.rangeLabel,l.range,true);
    return l;
}
// Docked controls use the same context/order, leaving the label strip above.
struct DockedBandValues {LayoutRect frequency,gain,q,order,range;};
inline DockedBandValues dockedBandValuesLayout(LayoutRect area,bool hasGain,bool hasRange,bool hasOrder) noexcept {
    DockedBandValues l;
    if(area.empty())return l;
    const int count=2+int(hasGain)+int(hasRange)+int(hasOrder),cell=area.w/count;
    const auto take=[&](bool last){
        const int w=last?area.w:cell;
        LayoutRect r{area.x,area.y,w,area.h};area.x+=w;area.w-=w;
        return r.inset(2,3);
    };
    l.frequency=take(false);
    if(hasGain)l.gain=take(false);
    l.q=take(!hasOrder&&!hasRange);
    if(hasOrder)l.order=take(!hasRange);
    if(hasRange)l.range=take(true);
    return l;
}
// Reserve an unobstructed plot margin. An island that cannot fit docks instead.
inline LayoutRect placeBandIsland(LayoutRect graph,int x,int y) noexcept {
    const auto area=graph.inset(6,6);
    if(area.w<320||area.h<islandHeight)return {};
    const int w=std::min(400,area.w),h=islandHeight;
    return {std::clamp(x,area.x,area.right()-w),std::clamp(y,area.y,area.bottom()-h),w,h};
}
inline LayoutRect defaultBandIsland(LayoutRect graph) noexcept {
    const int w=std::min(400,std::max(0,graph.w-12));
    return placeBandIsland(graph,graph.x+(graph.w-w)/2,graph.bottom()-islandHeight-6);
}
inline GraphFirstLayout bandControlLayout(int width,int height,bool inspector,bool floating) noexcept {
    if(floating){const auto l=graphFirstLayout(width,height,inspector,false);if(!defaultBandIsland(l.graph).empty())return l;}
    return graphFirstLayout(width,height,inspector);
}
// Closest safe side of the selected node; if space is too tight, maximize
// clearance instead. A manual pin intentionally overrides this preference.
inline LayoutRect contextualBandIsland(LayoutRect graph,int x,int y) noexcept {
    const auto initial=defaultBandIsland(graph);if(initial.empty())return {};
    x=std::clamp(x,graph.x,graph.right());y=std::clamp(y,graph.y,graph.bottom());
    constexpr int gap=16;
    const LayoutRect candidates[]{
        placeBandIsland(graph,x-initial.w/2,y+gap),
        placeBandIsland(graph,x-initial.w/2,y-gap-initial.h),
        placeBandIsland(graph,x+gap,y-initial.h/2),
        placeBandIsland(graph,x-gap-initial.w,y-initial.h/2),
        placeBandIsland(graph,graph.x,graph.y),
        placeBandIsland(graph,graph.right(),graph.y),
        placeBandIsland(graph,graph.x,graph.bottom()),
        placeBandIsland(graph,graph.right(),graph.bottom())};
    auto best=candidates[0];double bestScore=0.;bool have=false;
    for(auto r:candidates){
        const double dx=std::max({double(r.x)-x,0.,double(x)-r.right()}),dy=std::max({double(r.y)-y,0.,double(y)-r.bottom()});
        const double clearance=dx*dx+dy*dy;
        // Safe clearance preferred, then proximity. If no candidate clears
        // the node, select the greatest available distance from its centre.
        const double score=clearance>=gap*gap?1.e15-clearance:clearance;
        if(!have||score>bestScore){best=r;bestScore=score;have=true;}
    }
    return best;
}

}
