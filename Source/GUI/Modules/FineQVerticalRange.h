#pragma once
#include <algorithm>
#include <cmath>
namespace synthcat::gui::fineq {
// View-only dB mapping. The host parameter limits remain +/-30 dB.
struct VerticalRange {
    static constexpr bool valid(double db) noexcept {return db==3.||db==6.||db==12.||db==30.;}
    static double gain(double y,double db) noexcept {return db*(1.-2.*std::clamp(y,0.,1.));}
    static double y(double gain,double db) noexcept {return (db-gain)/(2.*db);}
    static double nodeY(double gain,double db) noexcept {return std::clamp(y(gain,db),0.,1.);}
    static int tickStep(double db) noexcept {return db==3.?1:db==6.?2:db==12.?4:10;}
};
}
