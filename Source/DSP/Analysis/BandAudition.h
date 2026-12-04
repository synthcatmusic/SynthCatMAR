#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dsp {
enum class AuditionRegion { band, low, high };
// Listen to the affected frequency region, including the rejected side of cuts.
// Host shape indices are append-only (Bell, Low Shelf, High Shelf, Low Cut,
// High Cut, Notch, Band Pass, Tilt Shelf, Flat Tilt, All Pass).
inline constexpr AuditionRegion auditionRegion(unsigned shape) noexcept {
    return shape==1||shape==3?AuditionRegion::low:
           shape==2||shape==4?AuditionRegion::high:AuditionRegion::band;
}
// Post-master, audio-thread-only TPT SVF. No extra latency. Regional audition
// rather than the EQ transfer function/delta. Shelves and cuts use a fixed
// Butterworth listening response; other shapes use the selected frequency/Q.
class BandAudition {
public:
    void prepare(double sampleRate) noexcept {
        rate=std::isfinite(sampleRate)&&sampleRate>=1000.&&sampleRate<=768000.?sampleRate:0.;
        step=rate>0.?1./std::max(1.,std::round(rate*.02)):1.;
        smoothing=rate>0.?1.-std::exp(-1./(rate*.01)):1.;
        reset();
    }
    void reset() noexcept {mix=0.;g=k=targetG=targetK=0.;lastHz=lastQ=0.;weights=targetWeights={};states={};}
    bool active() const noexcept {return mix>0.;}
    void process(float* left,float* right,int count,bool requested,double hz,double q,AuditionRegion region=AuditionRegion::band) noexcept {
        if(!left||count<=0||rate==0.){reset();return;}
        requested=requested&&std::isfinite(hz)&&std::isfinite(q)&&hz>0.&&q>0.;
        if(!requested&&!active())return;
        if(requested){
            hz=std::clamp(hz,10.,rate*.45);
            q=region==AuditionRegion::band?std::clamp(q,.1,30.):.7071067811865475;
            if(hz!=lastHz||q!=lastQ){
                targetG=std::tan(3.14159265358979323846*hz/rate);targetK=1./q;
                lastHz=hz;lastQ=q;
            }
            targetWeights={region==AuditionRegion::low?1.:0.,region==AuditionRegion::high?1.:0.};
            if(!active()){g=targetG;k=targetK;weights=targetWeights;states={};}
        }
        for(int i=0;i<count;++i){
            mix=std::clamp(mix+(requested?step:-step),0.,1.);
            if(mix<=0.){reset();break;}
            g+=(targetG-g)*smoothing;k+=(targetK-k)*smoothing;
            for(unsigned j=0;j<2;++j)weights[j]+=(targetWeights[j]-weights[j])*smoothing;
            const double a=1./(1.+g*(g+k)),b=g*a,c=g*b;
            const auto one=[&](float x,State& s){
                if(!std::isfinite(x)){s={};return 0.f;}
                const double v3=double(x)-s.two,v1=a*s.one+b*v3,v2=s.two+b*s.one+c*v3;
                s.one=2.*v1-s.one;s.two=2.*v2-s.two;
                const double low=v2,high=double(x)-k*v1-v2,band=k*v1;
                const double wet=weights[0]*low+weights[1]*high+(1.-weights[0]-weights[1])*band;
                return float((1.-mix)*double(x)+mix*.5*wet);
            };
            left[i]=one(left[i],states[0]);
            if(right)right[i]=one(right[i],states[1]);
        }
    }
private:
    struct State {double one=0.,two=0.;};
    std::array<State,2> states{};
    std::array<double,2> weights{},targetWeights{};
    double rate=0.,step=1.,smoothing=1.,mix=0.,g=0.,k=0.,targetG=0.,targetK=0.,lastHz=0.,lastQ=0.;
};
}
