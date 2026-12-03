#pragma once
#include "FixedLatencyEQBridge.h"
namespace synthcat::eq {
// OFF AUDIO THREAD. Requested stationary base response, not a measurement of
// audio, active-bank interpolation or dynamic/spectral gain. No bulk latency
// phase included for the linear FIR. Matrix [LL, LR, RL, RR] keeps routing.
class EQResponsePreview {
public:
    using Complex=std::complex<double>;
    using Matrix=std::array<Complex,4>;
    enum class Phase : unsigned { inactive, minimum, analog, minimumUnsupported, minimumDynamic, linear };
private:
    struct Band {LinearTarget target;Placement placement=Placement::stereo;Phase phase=Phase::inactive;};
    std::array<Band,slotCount> bands{};
    std::array<unsigned,slotCount> order{};
    LinearMatrixFIR fir;
    double rate=0.;unsigned width=0;bool linear=false;
    static Complex transfer(const Band& b,double fs,double hz) noexcept {
        if(b.target.identity)return 1.;
        return std::visit([&](const auto& k){if constexpr(std::is_same_v<std::decay_t<decltype(k)>,Coeff>)return centeredResponse(k,fs,hz);else return response(k,fs,hz);},b.target.kernel);
    }
public:
    bool prepare(double fs,unsigned ch,const FixedEQConfiguration& c) noexcept {
        try {
            if(!std::isfinite(fs)||fs<8000.||fs>384000.||(ch!=1&&ch!=2)||static_cast<unsigned>(c.mode)>2)return false;
            EQResponsePreview p;p.rate=fs;p.width=ch;p.linear=c.mode==HostEQMode::linear;p.order=c.eq.audio.order;
            std::array<bool,slotCount> seen{};
            for(auto id:p.order){if(id>=slotCount||seen[id])return false;seen[id]=true;}
            for(unsigned id=0;id<slotCount;++id){const auto& s=c.eq.audio.slots[id];const auto& d=c.eq.dynamics[id];auto& b=p.bands[id];
                if(ch==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
                if(!validDynamicSettings(d.detector)||!validAdaptiveSettings(d.adaptive)||!validKeySource(d.source))return false;
                const bool gainShape=s.shape==SlotShape::bell||s.shape==SlotShape::lowShelf||s.shape==SlotShape::highShelf;
                if(d.enabled&&(!gainShape||(p.linear&&s.enabled)))return false;
                b.placement=s.placement;
                // All Pass is supported by IIR but intentionally not LinearTarget.
                auto validation=s;validation.enabled=false;if(!b.target.configure(fs,validation))return false;
                if(!p.linear&&((s.shape==SlotShape::notch||s.shape==SlotShape::bandPass)&&std::fmod(s.order,2.)!=0.))return false;
                if(!p.linear&&s.shape==SlotShape::allPass&&std::floor(s.order)!=s.order)return false;
                if(!s.enabled)continue;
                if(s.shape==SlotShape::allPass){if(p.linear||std::floor(s.order)!=s.order)return false;CutDesign k;if(!design(fs,VariableShapeSettings{VariableShape::allPass,s.hz,s.q,static_cast<unsigned>(s.order)},k))return false;b.target.kernel=k;b.target.identity=false;}
                else if(!b.target.configure(fs,s))return false;
                if(b.target.identity&&!d.enabled)continue;
                if(p.linear)b.phase=Phase::linear;
                else if(c.mode==HostEQMode::minimum)b.phase=Phase::minimum;
                else if(d.enabled)b.phase=Phase::minimumDynamic;
                else if(gainShape){b.phase=Phase::analog;Coeff k;const auto shape=s.shape==SlotShape::bell?Shape::bell:s.shape==SlotShape::lowShelf?Shape::lowShelf:Shape::highShelf;
                    if(!designAnalogAnchored(fs,Settings{shape,s.hz,s.gainDb,s.q,s.shelfSlope},k))return false;
                    b.target.kernel=k;}
                else b.phase=Phase::minimumUnsupported;
            }
            if(p.linear&&!designLinearMatrix(fs,ch,c.eq.audio,c.resolution,p.fir))return false;
            *this=std::move(p);return true;
        }catch(...){return false;}
    }
    Phase phase(unsigned id) const noexcept{return id<slotCount?bands[id].phase:Phase::inactive;}
    // Per-band target (not windowed for linear mode). Magnitude in linear mode.
    bool bandResponse(unsigned id,double hz,Complex& out) const noexcept {
        if(!width||id>=slotCount||!std::isfinite(hz)||hz<0.||hz>rate*.5)return false;
        const auto h=transfer(bands[id],rate,hz);out=linear?Complex(std::abs(h)):h;return std::isfinite(out.real())&&std::isfinite(out.imag());
    }
    bool matrix(double hz,Matrix& out) const noexcept {
        if(!width||!std::isfinite(hz)||hz<0.||hz>rate*.5)return false;
        Matrix m{1.,0.,0.,width==2?1.:0.};
        if(linear){for(unsigned o=0;o<width;++o)for(unsigned i=0;i<width;++i){const auto& t=fir.taps[2*o+i];const auto d=fir.delay;
            double a=t[d];const double w=2.*linearPi*hz/rate;for(unsigned k=1;k<=d;++k)a+=2.*t[d+k]*std::cos(w*k);m[2*o+i]=a;}}
        else for(auto id:order){const auto& b=bands[id];if(b.target.identity)continue;const auto a=transfer(b,rate,hz);
            if(width==1){m[0]*=a;continue;}
            switch(b.placement){
                case Placement::stereo:for(auto& x:m)x*=a;break;
                case Placement::left:m[0]*=a;m[1]*=a;break;
                case Placement::right:m[2]*=a;m[3]*=a;break;
                case Placement::mid:case Placement::side:{const auto u=.5*(1.+a),v=.5*(a-1.)*(b.placement==Placement::mid?1.:-1.);const auto old=m;
                    for(unsigned i=0;i<2;++i){m[i]=u*old[i]+v*old[2+i];m[2+i]=v*old[i]+u*old[2+i];}break;}
            }
        }
        for(const auto& x:m)if(!std::isfinite(x.real())||!std::isfinite(x.imag()))return false;
        out=m;return true;
    }
};
}
