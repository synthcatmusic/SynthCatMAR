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
// Reserve an unobstructed plot margin. An island that cannot fit docks instead.
inline LayoutRect placeBandIsland(LayoutRect graph,int x,int y) noexcept {
    const auto area=graph.inset(6,6);
    if(area.w<320||area.h<116)return {};
    const int w=std::min(400,area.w),h=116;
    return {std::clamp(x,area.x,area.right()-w),std::clamp(y,area.y,area.bottom()-h),w,h};
}
inline LayoutRect defaultBandIsland(LayoutRect graph) noexcept {
    const int w=std::min(400,std::max(0,graph.w-12));
    return placeBandIsland(graph,graph.x+(graph.w-w)/2,graph.bottom()-122);
}
inline GraphFirstLayout bandControlLayout(int width,int height,bool inspector,bool floating) noexcept {
    if(floating){const auto l=graphFirstLayout(width,height,inspector,false);if(!defaultBandIsland(l.graph).empty())return l;}
    return graphFirstLayout(width,height,inspector);
}
}
