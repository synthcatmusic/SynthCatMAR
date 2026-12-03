#pragma once
#include "RoutedDynamicDetector.h"
#include "AdaptiveDynamics.h"

namespace synthcat::eq {
class AdaptiveRoutedDynamicDetector {
public:
    bool prepare(double fs,unsigned channels,const DynamicSettings& s,KeySource initial,const AdaptiveSettings& a={}) noexcept {
        if(!validAdaptiveSettings(a)||!validKeySource(initial)||!validDynamicSettings(s)||(channels!=1&&channels!=2)||
           (channels==1&&s.placement!=Placement::stereo&&s.placement!=Placement::left))return false;
        Coeff c;if(!design(fs,Settings{Shape::bandPass,s.hz,0.,s.q,1.},c))return false;
        for(auto& bank:banks)for(auto& f:bank)f.set(c);
        if(!adaptive.prepare(fs,s,a))return false;
        cfg=s;rate=fs;width=channels;length=static_cast<unsigned>(std::llround(fs*.020));
        rms=coefficient(fs,s.rmsMs);
        ready=true;reset(initial);return true;
    }
    struct PreparedControls {
        DynamicSettings settings{}; AdaptiveDynamics adaptive{};
        KeySource source=KeySource::internal; double rms=0.,rate=0.;
    };
    static bool prepareControls(double fs,const DynamicSettings& s,KeySource source,
                                const AdaptiveSettings& a,PreparedControls& out) noexcept {
        PreparedControls p;
        if(!validKeySource(source)||!p.adaptive.prepare(fs,s,a))return false;
        p.settings=s;p.source=source;p.rms=coefficient(fs,s.rmsMs);p.rate=fs;
        out=p;return true;
    }
    // Same detector geometry/measurement mode and cadence. No reset of
    // filter, peak/RMS, gain, control clock or source transition state.
    bool adoptControls(const PreparedControls& p) noexcept {
        const auto& s=p.settings;
        if(!ready||p.rate!=rate||s.hz!=cfg.hz||s.q!=cfg.q||s.mode!=cfg.mode||
           s.placement!=cfg.placement||s.controlFrames!=cfg.controlFrames||!validKeySource(p.source))return false;
        adaptive.adoptPreparedControls(p.adaptive);cfg=s;rms=p.rms;
        return setSource(p.source);
    }
    void reset(KeySource source) noexcept {
        for(auto& bank:banks)for(auto& f:bank)f.reset();
        adaptive.reset();previousWidth={};power={};peak=0.;count=0;reading={};remaining=0;
        target=validKeySource(source)?static_cast<unsigned>(source):0u;weights={};weights[target]=1.;start=weights;
    }
    bool setSource(KeySource source) noexcept {
        if(!ready||!validKeySource(source))return false;
        const auto i=static_cast<unsigned>(source);
        if(i!=target){adaptive.forget();start=weights;target=i;remaining=length;}return true;
    }
    KeySource source() const noexcept {return static_cast<KeySource>(target);}
    std::array<double,3> sourceWeights() const noexcept {return weights;}
    DynamicReading getReading() const noexcept {return reading;}
    AdaptiveReading getAdaptiveReading() const noexcept {return adaptive.reading();}
    DynamicReading process(StereoFrame local,KeyPair key={}) noexcept {
        if(!ready)return {};
        const auto l=filtered(0,{local.left,local.right,width});
        // Independent, continuously warm filters. A missing key resets its
        // filter history and immediately falls back to local magnitude.
        const auto p=filtered(1,key.pre),e=filtered(2,key.external);
        if(remaining){const double t=1.-double(--remaining)/length;
            for(unsigned j=0;j<3;++j)weights[j]=(1.-t)*start[j]+(j==target?t:0.);}
        auto m=l;
        if(weights[0]!=1.)for(unsigned c=0;c<2;++c){
            m[c]=weights[0]*l[c]+weights[1]*(available(key.pre)?p[c]:l[c])+weights[2]*(available(key.external)?e[c]:l[c]);
        }
        if(cfg.mode==DynamicDetectorMode::peak)peak=std::max(peak,std::max(m[0],m[1]));
        else{for(unsigned c=0;c<2;++c){power[c]+=rms*(m[c]*m[c]-power[c]);if(power[c]<1.e-100)power[c]=0.;}}
        if(++count==cfg.controlFrames){reading.levelDb=cfg.mode==DynamicDetectorMode::peak?20.*std::log10(std::max(peak,1.e-12)):
            10.*std::log10(std::max(std::max(power[0],power[1]),1.e-24));
            reading.targetDb=adaptive.target(reading.levelDb,remaining!=0);count=0;peak=0.;}
        const double a=adaptive.smoothingRate(reading.targetDb,reading.gainDb);
        reading.gainDb+=a*(reading.targetDb-reading.gainDb);if(std::abs(reading.gainDb)<1.e-12)reading.gainDb=0.;return reading;
    }
private:
    static bool available(KeySample s) noexcept {return s.channels==1||s.channels==2;}
    static double safe(double x) noexcept {return std::isfinite(x)?std::clamp(x,-1.e6,1.e6):0.;}
    static double coefficient(double fs,double ms) noexcept {return -std::expm1(-1000./(fs*ms));}
    std::array<double,2> filtered(unsigned bank,KeySample key) noexcept {
        const unsigned n=available(key)?key.channels:0u;
        if(previousWidth[bank]!=n){for(auto& f:banks[bank])f.reset();previousWidth[bank]=n;}
        if(!n)return {};
        const double l=safe(key.left),r=n==2?safe(key.right):l;
        double x=l;bool two=false;
        switch(cfg.placement){
            case Placement::stereo:two=n==2;break;
            case Placement::left:break;
            case Placement::right:x=r;break;
            case Placement::mid:x=.5*l+.5*r;break;
            case Placement::side:x=.5*l-.5*r;break;
        }
        const double a=std::abs(safe(banks[bank][0].process(x)));
        // A mono key in a linked stereo band drives both detector lanes.
        // Duplicating the magnitude also prevents channel-dependent RMS dips.
        const double b=two?std::abs(safe(banks[bank][1].process(r))):
            (cfg.placement==Placement::stereo&&bank!=0?a:0.);
        return {a,b};
    }
    AdaptiveDynamics adaptive{};DynamicSettings cfg{};std::array<std::array<Section,2>,3> banks{};
    std::array<unsigned,3> previousWidth{};std::array<double,3> weights{1.,0.,0.},start=weights;
    std::array<double,2> power{};double rms=0.,peak=0.,rate=0.;
    unsigned width=0,count=0,target=0,length=960,remaining=0;bool ready=false;DynamicReading reading{};
};
}
