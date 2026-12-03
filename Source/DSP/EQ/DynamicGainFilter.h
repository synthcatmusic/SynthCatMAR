#pragma once
#include "DynamicDetector.h"

namespace synthcat::eq {
// 8.4b: topology-preserving integrator, gain-only modulation. Single owner.
// Prepare fixed frequency/Q/shelf slope/placement while stopped. Gain supplied
// each sample in dB; static+dynamic clamped to the static kernel's +/-30 dB.
// No host automation, detector routing or 24-slot integration in this increment.
class DynamicGainFilter {
public:
    bool prepare(double fs,unsigned channels,SlotSettings s) noexcept {
        if(channels!=1&&channels!=2)return false;
        if(static_cast<unsigned>(s.placement)>4 || (channels==1&&s.placement!=Placement::stereo&&s.placement!=Placement::left))return false;
        Shape shape;
        switch(s.shape){case SlotShape::bell:shape=Shape::bell;break;case SlotShape::lowShelf:shape=Shape::lowShelf;break;case SlotShape::highShelf:shape=Shape::highShelf;break;default:return false;}
        Coeff check;if(!design(fs,Settings{shape,s.hz,s.gainDb,s.q,s.shelfSlope},check))return false;
        cfg=s;width=channels;g0=std::tan(3.14159265358979323846*effectiveHz(fs,s.hz)/fs);ready=true;rampFrames=std::max(1u,static_cast<unsigned>(std::llround(fs*.005)));baseNow=baseStart=baseGoal=s.gainDb;baseElapsed=rampFrames;reset();return true;
    }
    void reset() noexcept {states={};lastGain=100.;applied=0.;}
    // Audio owner; prepared topology is unchanged. Retarget from the current
    // base gain, independent of the detector's attack/release envelope.
    bool setBaseGain(double db) noexcept {
        if(!ready||!std::isfinite(db)||std::abs(db)>30.)return false;
        if(db!=baseGoal){baseStart=baseNow;baseGoal=db;baseElapsed=0;}
        return true;
    }
    double appliedGainDb() const noexcept {return applied;}
    StereoFrame process(StereoFrame x,double dynamicDb) noexcept {
        x.left=safe(x.left);x.right=width==2?safe(x.right):0.;
        if(!ready||!cfg.enabled)return x;
        if(baseElapsed<rampFrames){++baseElapsed;baseNow=baseElapsed==rampFrames?baseGoal:baseStart+(baseGoal-baseStart)*double(baseElapsed)/rampFrames;}
        const double gain=std::clamp(baseNow+(std::isfinite(dynamicDb)?std::clamp(dynamicDb,-30.,30.):0.),-30.,30.);
        if(gain!=lastGain)update(gain);
        applied=gain;
        if(width==1){x.left=run(states[0],x.left);return x;}
        switch(cfg.placement){
            case Placement::stereo:x.left=run(states[0],x.left);x.right=run(states[1],x.right);break;
            case Placement::left:x.left=run(states[0],x.left);break;
            case Placement::right:x.right=run(states[0],x.right);break;
            case Placement::mid:{const double m=.5*x.left+.5*x.right,d=run(states[0],m)-m;x.left+=d;x.right+=d;break;}
            case Placement::side:{const double s=.5*x.left-.5*x.right,d=run(states[0],s)-s;x.left+=d;x.right-=d;break;}
        }
        return x;
    }
private:
    struct State{double i1=0.,i2=0.;};
    static double safe(double x) noexcept {return std::isfinite(x)?std::clamp(x,-1.e6,1.e6):0.;}
    void update(double db) noexcept {
        const double A=std::exp(db*0.0575646273248511421),A2=A*A;
        double g=g0,k=1./(cfg.q*A);m0=1.;m1=k*(A2-1.);m2=0.;
        if(cfg.shape!=SlotShape::bell){
            k=std::sqrt((A+1./A)*(1./cfg.shelfSlope-1.)+2.);
            if(cfg.shape==SlotShape::lowShelf){g=g0/std::sqrt(A);m1=k*(A-1.);m2=A2-1.;}
            else{g=g0*std::sqrt(A);m0=A2;m1=k*(1.-A)*A;m2=1.-A2;}
        }
        a1=1./(1.+g*(g+k));a2=g*a1;a3=g*a2;lastGain=db;
    }
    double run(State& s,double x) noexcept {
        const double v3=x-s.i2,v1=a1*s.i1+a2*v3,v2=s.i2+a2*s.i1+a3*v3;
        const double n1=2.*v1-s.i1,n2=2.*v2-s.i2;
        const double y=lastGain==0.?x:m0*x+m1*v1+m2*v2;
        if(!std::isfinite(y)||!std::isfinite(n1)||!std::isfinite(n2)){s={};return 0.;}
        s.i1=std::abs(n1)<1.e-100?0.:n1;s.i2=std::abs(n2)<1.e-100?0.:n2;return y;
    }
    SlotSettings cfg{};std::array<State,2> states{};unsigned width=0;bool ready=false;
    unsigned rampFrames=1,baseElapsed=1;double baseNow=0.,baseStart=0.,baseGoal=0.;
    double g0=0.,a1=0.,a2=0.,a3=0.,m0=1.,m1=0.,m2=0.,lastGain=100.,applied=0.;
};
}
