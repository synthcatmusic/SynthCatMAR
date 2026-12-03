#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

namespace synthcat::eq {
// Phase 8.1a research kernel: static, double-precision, one section per channel.
// RBJ Audio EQ Cookbook (W3C): https://www.w3.org/TR/audio-eq-cookbook/
// Design off audio thread; set/reset only on the owning thread while stopped.
enum class Shape { bell, lowShelf, highShelf, lowCut, highCut, notch, bandPass, allPass };
struct Settings { Shape shape=Shape::bell; double hz=1000., gainDb=0., q=.7071067811865476, shelfSlope=1.; };
struct Coeff { double b0=1.,b1=0.,b2=0.,a1=0.,a2=0.; };
inline bool stable(Coeff c) noexcept {
    return std::isfinite(c.b0)&&std::isfinite(c.b1)&&std::isfinite(c.b2)&&std::isfinite(c.a1)&&std::isfinite(c.a2)
        && std::abs(c.a2)<1. && 1.+c.a1+c.a2>0. && 1.-c.a1+c.a2>0.;
}
inline double effectiveHz(double fs,double hz) noexcept {return std::clamp(hz,10.,std::min(30000.,.49*fs));}
inline bool design(double fs,Settings s,Coeff& out) noexcept {
    if(!std::isfinite(fs)||fs<8000.||fs>384000.||!std::isfinite(s.hz)||!std::isfinite(s.gainDb)||!std::isfinite(s.q)||!std::isfinite(s.shelfSlope)
       ||s.hz<10.||s.hz>30000.||s.gainDb< -30.||s.gainDb>30.||s.q<.1||s.q>30.||s.shelfSlope<.1||s.shelfSlope>1.)return false;
    if(static_cast<unsigned>(s.shape)>static_cast<unsigned>(Shape::allPass))return false;
    if(s.gainDb==0.&&(s.shape==Shape::bell||s.shape==Shape::lowShelf||s.shape==Shape::highShelf)){out={};return true;}
    constexpr double pi=3.1415926535897932384626433832795;
    const double w=2.*pi*effectiveHz(fs,s.hz)/fs,c=std::cos(w),sin=std::sin(w),alpha=sin/(2.*s.q),A=std::pow(10.,s.gainDb/40.);
    // Half-angle forms avoid subtraction cancellation for near-DC cut filters.
    const double sh=std::sin(w/2),ch=std::cos(w/2);
    double b0=0.,b1=0.,b2=0.,a0=1.+alpha,a1=-2.*c,a2=1.-alpha;
    switch(s.shape){
    case Shape::bell: b0=1.+alpha*A;b1=-2.*c;b2=1.-alpha*A;a0=1.+alpha/A;a2=1.-alpha/A;break;
    case Shape::lowCut: b0=ch*ch;b1=-2.*b0;b2=b0;break;
    case Shape::highCut: b0=sh*sh;b1=2.*b0;b2=b0;break;
    case Shape::notch: b0=1.;b1=-2.*c;b2=1.;break;
    case Shape::bandPass: b0=alpha;b1=0.;b2=-alpha;break;
    case Shape::allPass: b0=a2;b1=a1;b2=a0;break;
    case Shape::lowShelf:
    case Shape::highShelf: {
        const double ap=A+1.,am=A-1.;
        const double t=std::sqrt(A)*sin*std::sqrt((A+1./A)*(1./s.shelfSlope-1.)+2.);
        if(s.shape==Shape::lowShelf){b0=A*(ap-am*c+t);b1=2.*A*(am-ap*c);b2=A*(ap-am*c-t);a0=ap+am*c+t;a1=-2.*(am+ap*c);a2=ap+am*c-t;}
        else{b0=A*(ap+am*c+t);b1=-2.*A*(am+ap*c);b2=A*(ap+am*c-t);a0=ap-am*c+t;a1=2.*(am-ap*c);a2=ap-am*c-t;}
        break;
    }}
    const Coeff next{b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};if(!stable(next))return false;out=next;return true;
}
inline std::complex<double> response(Coeff c,double fs,double hz) noexcept {
    constexpr double pi=3.1415926535897932384626433832795;
    const auto z=std::polar(1.,-2.*pi*hz/fs),z2=z*z;
    return (c.b0+c.b1*z+c.b2*z2)/(1.+c.a1*z+c.a2*z2);
}
class Section {
public:
    bool set(Coeff v) noexcept {if(!stable(v))return false;c=v;reset();return true;}
    void reset() noexcept {s1=s2=0.;}
    double process(double x) noexcept {
        if(!std::isfinite(x))x=0.;
        const double y=c.b0*x+s1,n1=c.b1*x-c.a1*y+s2,n2=c.b2*x-c.a2*y;
        if(!std::isfinite(y)||!std::isfinite(n1)||!std::isfinite(n2)){reset();return 0.;}
        s1=std::abs(n1)<1e-100?0.:n1;s2=std::abs(n2)<1e-100?0.:n2;return y;
    }
private: Coeff c{};double s1=0.,s2=0.;
};
}
