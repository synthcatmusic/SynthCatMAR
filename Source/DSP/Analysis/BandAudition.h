#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dsp {
// Post-master, audio-thread-only, zero additional latency. Constant-peak TPT
// band-pass audition centred on the selected band's frequency and Q. Not the
// EQ band's transfer function or delta. Independent stereo filter memories.
class BandAudition {
public:
    void prepare(double sampleRate) noexcept {
        rate=std::isfinite(sampleRate)&&sampleRate>=1000.&&sampleRate<=768000.?sampleRate:0.;
        step=rate>0.?1./std::max(1.,std::round(rate*.02)):1.;
        smoothing=rate>0.?1.-std::exp(-1./(rate*.01)):1.;
        reset();
    }
    void reset() noexcept {mix=0.;g=k=targetG=targetK=0.;lastHz=lastQ=0.;states={};}
    bool active() const noexcept {return mix>0.;}
    void process(float* left,float* right,int count,bool requested,double hz,double q) noexcept {
        if(!left||count<=0||rate==0.){reset();return;}
        requested=requested&&std::isfinite(hz)&&std::isfinite(q)&&hz>0.&&q>0.;
        if(!requested&&!active())return;
        if(requested){
            hz=std::clamp(hz,10.,rate*.45);q=std::clamp(q,.1,30.);
            if(hz!=lastHz||q!=lastQ){
                targetG=std::tan(3.14159265358979323846*hz/rate);targetK=1./q;
                lastHz=hz;lastQ=q;
            }
            if(!active()){g=targetG;k=targetK;states={};}
        }
        for(int i=0;i<count;++i){
            mix=std::clamp(mix+(requested?step:-step),0.,1.);
            if(mix<=0.){reset();break;} // untouched dry samples for remainder
            g+=(targetG-g)*smoothing;k+=(targetK-k)*smoothing;
            const double a=1./(1.+g*(g+k)),b=g*a,c=g*b;
            const auto one=[&](float x,State& s){
                if(!std::isfinite(x)){s={};return 0.f;}
                const double v3=double(x)-s.two,v1=a*s.one+b*v3,v2=s.two+b*s.one+c*v3;
                s.one=2.*v1-s.one;s.two=2.*v2-s.two;
                // -6.02 dB audition headroom, no gain compensation or clipping.
                return float((1.-mix)*double(x)+mix*.5*k*v1);
            };
            left[i]=one(left[i],states[0]);
            if(right)right[i]=one(right[i],states[1]);
        }
    }
private:
    struct State {double one=0.,two=0.;};
    std::array<State,2> states{};
    double rate=0.,step=1.,smoothing=1.,mix=0.,g=0.,k=0.,targetG=0.,targetK=0.,lastHz=0.,lastQ=0.;
};
}
