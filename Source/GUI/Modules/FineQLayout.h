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
inline GraphFirstLayout graphFirstLayout(int width,int height,bool showInspector) noexcept {
    GraphFirstLayout l;
    auto area=LayoutRect{0,0,std::max(0,width),std::max(0,height)}.inset(10,10);
    l.header=area.top(27);l.presets=area.top(25);l.tools=area.top(25);
    l.advanced=l.tools.rightColumn(std::min(88,l.tools.w/4));
    l.footer=area.bottomRow(35);
    auto band=area.bottomRow(66);l.bandSelect=band.top(26);band.top(12);l.bandValues=band;
    if(showInspector){l.inspector=area.rightColumn(std::min(285,area.w/2));area.rightColumn(6);}
    l.graph=area.inset(32,8);l.graph.bottomRow(14); // frequency ruler below plot
    return l;
}
}
