#pragma once
#include "StaticSlotEngine.h"

namespace synthcat::eq {
// 8.4a: independent feed-forward detector/gain computer. No programme write.
// Prepare/reset only on the owning thread while stopped. process() is bounded,
// allocation-free and single-owner. Host automation and EQ gain application later.
enum class DynamicDetectorMode : std::uint8_t { peak, rms };
struct DynamicSettings {
    DynamicDetectorMode mode=DynamicDetectorMode::peak;
    Placement placement=Placement::stereo;
    double hz=1000., q=1., thresholdDb=-24., ratio=4., kneeDb=6.;
    double attackMs=10., releaseMs=100., rangeDb=-6., rmsMs=30.;
    unsigned controlFrames=8;
};
inline bool validDynamicSettings(const DynamicSettings& s) noexcept {
    const auto within=[](double x,double lo,double hi){return std::isfinite(x)&&x>=lo&&x<=hi;};
    return static_cast<unsigned>(s.mode)<=1&&static_cast<unsigned>(s.placement)<=4
        &&within(s.hz,10,30000)&&within(s.q,.1,30)&&within(s.thresholdDb,-100,0)
        &&within(s.ratio,1,40)&&within(s.kneeDb,0,24)&&within(s.attackMs,.01,1000)
        &&within(s.releaseMs,1,5000)&&within(s.rangeDb,-30,30)&&within(s.rmsMs,1,1000)
        &&s.controlFrames>=1&&s.controlFrames<=32;
}
// Caller supplies validated settings. Signed range is a cap, not a threshold
// direction selector: positive boost and negative cut both react above threshold.
inline double dynamicTargetDb(double levelDb,const DynamicSettings& s) noexcept {
    if(!std::isfinite(levelDb)||s.rangeDb==0.||s.ratio==1.)return 0.;
    const double d=levelDb-s.thresholdDb,w=s.kneeDb;
    double over=0.;
    if(w>0.&&d>-.5*w&&d<.5*w){const double u=d+.5*w;over=u*u/(2.*w);}
    else if(d>=.5*w)over=std::max(0.,d);
    const double amount=std::min(std::abs(s.rangeDb),over*(1.-1./s.ratio));
    return std::copysign(amount,s.rangeDb);
}
struct DynamicReading {double levelDb=-240.,targetDb=0.,gainDb=0.;};
class DynamicDetector {
public:
    bool prepare(double fs,unsigned channels,const DynamicSettings& s) noexcept {
        if(!validDynamicSettings(s)||(channels!=1&&channels!=2)||
           (channels==1&&s.placement!=Placement::stereo&&s.placement!=Placement::left))return false;
        Coeff c;
        if(!design(fs,Settings{Shape::bandPass,s.hz,0.,s.q,1.},c))return false;
        for(auto& f:filters)f.set(c);
        cfg=s;lanes=channels==2&&s.placement==Placement::stereo?2u:1u; width=channels;
        attack=coefficient(fs,s.attackMs);release=coefficient(fs,s.releaseMs); rms=coefficient(fs,s.rmsMs);
        ready=true;reset();return true;
    }
    void reset() noexcept {for(auto& f:filters)f.reset();power={};peak=0.;count=0;reading={};}
    DynamicReading process(StereoFrame key) noexcept {
        if(!ready)return {};
        const double l=safe(key.left),r=width==2?safe(key.right):0.;
        double x=l;
        if(width==2){switch(cfg.placement){
            case Placement::stereo:case Placement::left:break;
            case Placement::right:x=r;break;
            case Placement::mid:x=.5*l+.5*r;break;
            case Placement::side:x=.5*l-.5*r;break;
        }}
        const double a=safe(filters[0].process(x));
        const double b=lanes==2?safe(filters[1].process(r)):0.;
        if(cfg.mode==DynamicDetectorMode::peak)peak=std::max(peak,std::max(std::abs(a),std::abs(b)));
        else{
            power[0]+=rms*(a*a-power[0]);
            power[1]+=rms*(b*b-power[1]);
            for(auto& p:power)if(p<1.e-100)p=0.;
        }
        if(++count==cfg.controlFrames){
            reading.levelDb=cfg.mode==DynamicDetectorMode::peak?20.*std::log10(std::max(peak,1.e-12)):
                10.*std::log10(std::max(std::max(power[0],power[1]),1.e-24));
            reading.targetDb=dynamicTargetDb(reading.levelDb,cfg);count=0;peak=0.;
        }
        const double rate=std::abs(reading.targetDb)>std::abs(reading.gainDb)?attack:release;
        reading.gainDb+=rate*(reading.targetDb-reading.gainDb);
        if(std::abs(reading.gainDb)<1.e-12)reading.gainDb=0.;
        return reading;
    }
    DynamicReading getReading() const noexcept {return reading;}
private:
    static double coefficient(double fs,double ms) noexcept {return -std::expm1(-1000./(fs*ms));}
    static double safe(double x) noexcept {return std::isfinite(x)?std::clamp(x,-1.e6,1.e6):0.;}
    DynamicSettings cfg{};std::array<Section,2> filters{};std::array<double,2> power{};
    double attack=0.,release=0.,rms=0.,peak=0.;unsigned count=0,width=0,lanes=0;bool ready=false;
    DynamicReading reading{};
};
}
