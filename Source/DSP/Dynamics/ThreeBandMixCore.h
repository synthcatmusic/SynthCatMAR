#pragma once
#include "ThreeBandDynamicsCore.h"
#include <limits>

namespace synthcat::dynamics {
struct ThreeBandMixSettings {
    struct Band { double makeupDb=0., mix=1.; bool solo=false, mute=false; };
    std::array<Band,3> bands{};
    double mix=1.;
    bool bypass=false;
};
// Standalone mixer; all controls owned by the processing thread. Fixed crossover; dynamics and mix controls independently automated.
class ThreeBandMixCore {
public:
    struct Frame { float left=0.f,right=0.f; };
    static constexpr int maxBlockSize=2048;
    bool prepare(double fs,int channels,double lowHz=180.,double highHz=2500.,std::size_t partition=256,
                 const std::array<ThreeBandSettings,3>& dynamics={},ThreeBandMixSettings settings={}) {
        if(channels!=1&&channels!=2)return false;
        ThreeBandMixCore next;
        if(!next.core.prepare(fs,lowHz,highHz,partition,dynamics))return false;
        next.delay.resize(next.latencySamples()+1);
        next.channelCount=channels;next.rampSamples=static_cast<unsigned>(std::llround(fs*.020));
        next.setTargets(settings);next.reset();*this=std::move(next);return true;
    }
    std::size_t latencySamples() const noexcept {return core.latencySamples();}
    void setDynamicsTargets(const std::array<ThreeBandSettings,3>& settings) noexcept {
        if(channelCount)core.setDynamicsTargets(settings);
    }
    void setTargets(const ThreeBandMixSettings& s) noexcept {
        if(!channelCount)return;
        bool solo=false;for(const auto& b:s.bands)solo=solo||b.solo;
        for(std::size_t k=0;k<3;++k){
            const auto& b=s.bands[k];
            makeup[k].set(std::pow(10.,bounded(b.makeupDb,-24.,24.,0.)/20.),rampSamples);
            bandMix[k].set(bounded(b.mix,0.,1.,1.),rampSamples);
            audible[k].set(!b.mute&&(!solo||b.solo)?1.:0.,rampSamples);
        }
        mix.set(bounded(s.mix,0.,1.,1.),rampSamples);
        enabled.set(s.bypass?0.:1.,rampSamples);
    }
    void reset() noexcept {
        core.reset();std::fill(delay.begin(),delay.end(),Frame{});position=0;
        for(std::size_t k=0;k<3;++k){makeup[k].snap();bandMix[k].snap();audible[k].snap();}
        mix.snap();enabled.snap();
    }
    Frame process(float l,float r) noexcept {
        if(!channelCount)return {};
        l=finite(l);r=channelCount==1?l:finite(r);
        const auto bands=core.process(l,r);
        delay[position]={l,r};position=position+1==delay.size()?0:position+1;
        const auto dry=delay[position];
        double wetL=0.,wetR=0.;bool neutralL=true,neutralR=true;
        for(std::size_t k=0;k<3;++k){
            const auto& b=bands.bands[k];const double m=bandMix[k].next(),g=makeup[k].next(),a=audible[k].next();
            const double gl=a*((1.-m)+m*b.gain.left*g),gr=a*((1.-m)+m*b.gain.right*g);
            wetL+=b.inputLeft*gl;wetR+=b.inputRight*gr;
            neutralL=neutralL&&gl==1.;neutralR=neutralR&&gr==1.;
        }
        const double weight=mix.next()*enabled.next();
        return {render(dry.left,wetL,weight,neutralL),render(dry.right,wetR,weight,neutralR)};
    }
    // In-place planar buffers, distinct nonoverlapping channels. Invalid calls leave state unchanged.
    bool processBlock(float* const* channels,int countChannels,int count) noexcept {
        if(!channelCount||countChannels!=channelCount||count<0||count>maxBlockSize)return false;
        if(!count)return true;
        if(!channels||!channels[0]||(countChannels==2&&(!channels[1]||channels[0]==channels[1])))return false;
        auto* l=channels[0];auto* r=countChannels==2?channels[1]:nullptr;
        for(int i=0;i<count;++i){const auto y=process(l[i],r?r[i]:l[i]);l[i]=y.left;if(r)r[i]=y.right;}
        return true;
    }
private:
    struct Ramp {
        double value=1.,target=1.,step=0.;unsigned remaining=0;
        void set(double x,unsigned n) noexcept {if(x!=target){target=x;remaining=n;step=(x-value)/n;}}
        void snap() noexcept {value=target;remaining=0;step=0.;}
        double next() noexcept {if(remaining&&--remaining==0)snap();else if(remaining)value+=step;return value;}
    };
    static double bounded(double x,double lo,double hi,double fallback) noexcept {return std::isfinite(x)?std::clamp(x,lo,hi):fallback;}
    static float finite(float x) noexcept {return std::isfinite(x)?x:0.f;}
    static float render(float dry,double wet,double w,bool neutral) noexcept {
        if(w==0.||neutral)return dry;
        const double y=w==1.?wet:static_cast<double>(dry)*(1.-w)+wet*w;
        constexpr double limit=std::numeric_limits<float>::max();
        return static_cast<float>(std::clamp(y,-limit,limit));
    }
    ThreeBandDynamicsCore core;
    std::vector<Frame> delay;
    std::size_t position=0;
    std::array<Ramp,3> makeup{},bandMix{},audible{};
    Ramp mix,enabled;
    unsigned rampSamples=960;
    int channelCount=0;
};
} // namespace synthcat::dynamics
