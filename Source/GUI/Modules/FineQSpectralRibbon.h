#pragma once
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::gui::fineq {
// Screen-space ribbon with monotone x and nonnegative thickness. Retain all
// vertices (including repeated x and zero-width/zero-depth regions). For this
// geometry one perimeter has the same winding interior as adjacent quads.
template<std::size_t Capacity> class SpectralRibbon final {
public:
    struct Point {float x=0.f,base=0.f,cut=0.f;};
    bool append(float x,float base,float cut) noexcept {
        if(!valid||count==Capacity||!std::isfinite(x)||!std::isfinite(base)||!std::isfinite(cut)||cut<base||
           (count&&x<points[count-1].x)){valid=false;return false;}
        points[count++]={x,base,cut};return true;
    }
    std::size_t size() const noexcept {return count;}
    bool usable() const noexcept {return valid&&count>=2;}
    template<class Visitor> bool visitFill(Visitor&& visit) const {
        if(!usable())return false;
        for(std::size_t i=0;i<count;++i)visit(points[i].x,points[i].base,i==0);
        for(std::size_t i=count;i-->0;)visit(points[i].x,points[i].cut,false);
        return true;
    }
    template<class Visitor> bool visitTrace(Visitor&& visit) const {
        if(!usable())return false;
        for(std::size_t i=0;i<count;++i)visit(points[i].x,points[i].cut,i==0);
        return true;
    }
private:
    std::array<Point,Capacity> points{};
    std::size_t count=0;
    bool valid=true;
};
}
