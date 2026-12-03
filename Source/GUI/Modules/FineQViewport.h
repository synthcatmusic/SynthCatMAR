#pragma once
#include <algorithm>
#include <cmath>
namespace synthcat::gui::fineq {
// View only: coordinates refer to the full logarithmic frequency axis [0,1].
// No parameter, DSP, or worker state. Eightfold maximum magnification.
class Viewport {
public:
    static constexpr double minimumSpan=.125;
    double start() const noexcept{return lo;}
    double span() const noexcept{return width;}
    double end() const noexcept{return lo+width;}
    double toFull(double x) const noexcept{return lo+std::clamp(x,0.,1.)*width;}
    double toView(double x) const noexcept{return (x-lo)/width;}
    bool contains(double x) const noexcept{return std::isfinite(x)&&x>=lo&&x<=end();}
    void reset() noexcept{lo=0.;width=1.;}
    // Zoom factor >1 magnifies. Preserve the anchor unless an axis edge is reached.
    bool zoom(double anchor,double factor) noexcept {
        if(!std::isfinite(anchor)||!std::isfinite(factor)||factor<=0.)return false;
        anchor=std::clamp(anchor,0.,1.);const auto fixed=toFull(anchor);
        width=std::clamp(width/factor,minimumSpan,1.);
        lo=std::clamp(fixed-anchor*width,0.,1.-width);return true;
    }
    // Dragging right moves the displayed content right.
    bool pan(double dx) noexcept {
        if(!std::isfinite(dx))return false;
        lo=std::clamp(lo-std::clamp(dx,-2.,2.)*width,0.,1.-width);return true;
    }
    // Absolute ruler gesture from the original view, avoiding cumulative drift.
    bool gesture(double anchor,double dx,double dy) noexcept {
        if(!std::isfinite(anchor)||!std::isfinite(dx)||!std::isfinite(dy))return false;
        if(!zoom(anchor,std::exp2(-std::clamp(dy,-2.,2.)*4.)))return false;
        return pan(dx);
    }
private:
    double lo=0.,width=1.;
};
}
