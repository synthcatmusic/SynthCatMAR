#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace synthcat::dynamics {
// Single-owner experimental mixer for already latency-aligned engine outputs.
// Zero extra sample delay. Bounded gain is not a phase correction.
class ThreeBandAdaptivePhaseMix {
public:
    using Frame=std::array<double,2>;
    enum class Policy { linear, bounded3dB, bounded6dB, quietBounded3dB };
    bool prepare(double fs,Policy p,bool linearPhase=false) noexcept {
        if(!std::isfinite(fs)||fs<44100.||fs>192000.||
           (p!=Policy::linear&&p!=Policy::bounded3dB&&p!=Policy::bounded6dB&&p!=Policy::quietBounded3dB))return false;
        policy=p; duration=static_cast<unsigned>(std::llround(fs*.005));
        maxWait=static_cast<unsigned>(std::llround(fs*.015));
        alpha=-std::expm1(-1./(fs*.002)); prepared=true;reset(linearPhase);return true;
    }
    void reset(bool linearPhase=false) noexcept {
        target=linearPhase;weight=target?1.:0.;remaining=wait=0;step=0.;ea=eb=cross=0.;lastGain=1.;
    }
    void request(bool linearPhase) noexcept {
        if(!prepared||linearPhase==target)return;
        target=linearPhase;
        if(weight==(target?1.:0.)){wait=remaining=0;step=0.;return;}
        if(policy==Policy::quietBounded3dB&&remaining==0){wait=maxWait;return;}
        start();
    }
    bool pending()const noexcept{return wait!=0||remaining!=0;}
    bool waiting()const noexcept{return wait!=0;}
    double linearWeight()const noexcept{return weight;}
    double correctionGain()const noexcept{return lastGain;}
    static constexpr unsigned latencySamples()noexcept{return 0;}
    Frame process(Frame a,Frame b)noexcept {
        if(!prepared)return {};
        for(auto* f:{&a,&b})for(auto& x:*f) x=std::isfinite(x)?std::clamp(x,-1.e6,1.e6):0.;
        // Stereo-linked energy and covariance, continuously warm even at endpoints.
        if(policy!=Policy::linear){
            const double pa=.5*(a[0]*a[0]+a[1]*a[1]),pb=.5*(b[0]*b[0]+b[1]*b[1]),pc=.5*(a[0]*b[0]+a[1]*b[1]);
            ea+=(pa-ea)*alpha;eb+=(pb-eb)*alpha;cross+=(pc-cross)*alpha;
            if(ea<1.e-30)ea=0.;
            if(eb<1.e-30)eb=0.;
            if(std::abs(cross)<1.e-30)cross=0.;
        }
        if(wait){ // Quiet gate at -50 dBFS RMS, with bounded 15 ms waiting.
            if(std::max(ea,eb)<=1.e-5||--wait==0){wait=0;start();}
        }
        if(remaining&&--remaining==0)weight=target?1.:0.;else if(remaining)weight=std::clamp(weight+step,0.,1.);
        lastGain=1.;if(weight==0.)return a;if(weight==1.)return b;
        const double u=1.-weight,v=weight;
        if(policy!=Policy::linear&&cross<0.){
            const double uncorr=u*u*ea+v*v*eb;
            const double actual=std::max(0.,uncorr+2.*u*v*cross);
            // Regularization avoids unbounded gains at exact opposition/silence.
            // Target is uncorrelated mixture power, not full endpoint power.
            const double cap=policy==Policy::bounded6dB?1.9952623149688795:1.4125375446227544;
            lastGain=std::clamp(std::sqrt((uncorr+1.e-12)/(actual+1.e-12)),1.,cap);
        }
        return {lastGain*(u*a[0]+v*b[0]),lastGain*(u*a[1]+v*b[1])};
    }
private:
    void start()noexcept{remaining=duration;step=((target?1.:0.)-weight)/duration;}
    Policy policy=Policy::linear;bool prepared=false,target=false;
    unsigned duration=1,maxWait=1,remaining=0,wait=0;
    double weight=0.,step=0.,alpha=0.,ea=0.,eb=0.,cross=0.,lastGain=1.;
};
} // namespace synthcat::dynamics
