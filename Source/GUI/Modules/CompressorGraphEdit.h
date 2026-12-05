#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::gui::compressorGraph {
enum class Field { threshold, ratio, knee, none };
struct Point { double x=0.,y=0.; };
struct Geometry {
    double w=0.,h=0.;
    bool valid() const noexcept {return std::isfinite(w)&&std::isfinite(h)&&w>=80.&&h>=64.;}
    Point handle(Field field,double threshold,double ratio,double knee) const noexcept {
        if(!valid())return {};
        const auto x=[&](double db){return std::clamp((db+80.)/80.*w,9.,w-9.);};
        switch(field){
            case Field::threshold:return {x(threshold),9.};
            case Field::ratio:return {w-9.,23.+(h-46.)*std::log(std::clamp(ratio,1.,40.))/std::log(40.)};
            case Field::knee:return {x(threshold-knee*.5),h-9.};
            default:return {};
        }
    }
    Field hit(Point p,double threshold,double ratio,double knee) const noexcept {
        if(!valid()||!std::isfinite(p.x)||!std::isfinite(p.y))return Field::none;
        Field best=Field::none;double distance=81.;
        for(auto f:{Field::threshold,Field::ratio,Field::knee}){
            const auto q=handle(f,threshold,ratio,knee);
            const double d=(p.x-q.x)*(p.x-q.x)+(p.y-q.y)*(p.y-q.y);
            if(d<=distance){best=f;distance=d;}
        }
        return best;
    }
    double drag(Field f,double start,double dx,double dy) const noexcept {
        if(!valid()||!std::isfinite(start)||!std::isfinite(dx)||!std::isfinite(dy))return start;
        switch(f){
            case Field::threshold:return std::clamp(start+80.*(dx/w),-80.,0.);
            case Field::ratio:return std::exp(std::clamp(std::log(std::clamp(start,1.,40.))+dy/std::max(1.,h-46.)*std::log(40.),0.,std::log(40.)));
            case Field::knee:return std::clamp(start-160.*(dx/w),0.,24.);
            default:return start;
        }
    }
};
}
