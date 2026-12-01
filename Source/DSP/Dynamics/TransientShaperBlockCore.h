#pragma once
#include "TransientShaperCore.h"
#include "TransientShaperHistory.h"

namespace synthcat::dynamics {
// Single processing owner; host chain owns bypass and block segmentation.
class TransientShaperBlockCore {
public:
    static constexpr int maxBlockSize=2048;
    struct GainRange { double minimumDb=0., maximumDb=0.; };
    bool prepare(double fs,int channels,TransientSettings initial={},double wet=1.) noexcept {
        preparedChannels=0; range={};history.prepare(0.);
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(channels!=1&&channels!=2))return false;
        core.prepare(fs,initial); rampLength=static_cast<unsigned>(std::round(fs*.020));
        mixValue=mixTarget=boundMix(wet); mixRemaining=0;
        history.prepare(fs);preparedChannels=channels;return true;
    }
    void reset() noexcept {if(preparedChannels)core.reset();mixValue=mixTarget;mixRemaining=0;range={};history.reset();}
    void setTargets(TransientSettings s) noexcept {if(preparedChannels)core.setTargets(s);}
    void setMix(double wet) noexcept {
        wet=boundMix(wet);
        if(!preparedChannels||wet==mixTarget)return;
        mixTarget=wet;mixRemaining=rampLength;
        mixStep=(mixTarget-mixValue)/static_cast<double>(mixRemaining);
    }
    static constexpr int latencySamples() noexcept {return 0;}
    bool readHistory(TransientShaperHistory::Snapshot& out,bool reusePrevious=false) const noexcept {return history.read(out,reusePrevious);}
    GainRange lastGainRange() const noexcept {return range;}
    // Buffers must be distinct, nonoverlapping and at least count samples long.
    // Empty and rejected calls leave samples, detector and last range unchanged.
    bool process(float* const* channels,int channelCount,int count) noexcept {
        if(!preparedChannels||channelCount!=preparedChannels||count<0||count>maxBlockSize)return false;
        if(count==0)return true;
        if(!channels||!channels[0]||(channelCount==2&&(!channels[1]||channels[0]==channels[1])))return false;
        auto* l=channels[0];auto* r=channelCount==2?channels[1]:nullptr;
        range={24.,-24.};
        for(int i=0;i<count;++i){
            const float dryL=finite(l[i]),dryR=r?finite(r[i]):dryL;
            const auto y=core.process(dryL,dryR);
            if(mixRemaining){if(--mixRemaining==0)mixValue=mixTarget;else mixValue+=mixStep;}
            l[i]=blend(dryL,y.left,mixValue);if(r)r[i]=blend(dryR,y.right,mixValue);
            history.push(dryL,dryR,l[i],r?r[i]:l[i],y.gainDb);
            range.minimumDb=std::min(range.minimumDb,y.gainDb);
            range.maximumDb=std::max(range.maximumDb,y.gainDb);
        }
        return true;
    }
private:
    static float finite(float x) noexcept {return std::isfinite(x)?x:0.f;}
    static double boundMix(double x) noexcept {return std::isfinite(x)?std::clamp(x,0.,1.):1.;}
    static float blend(float dry,float wet,double weight) noexcept {
        if(weight<=0.||dry==wet)return dry;
        if(weight>=1.)return wet;
        return static_cast<float>(static_cast<double>(dry)+(static_cast<double>(wet)-dry)*weight);
    }
    double mixValue=1.,mixTarget=1.,mixStep=0.;
    unsigned rampLength=960,mixRemaining=0;
    TransientShaperCore core;
    TransientShaperHistory history;
    GainRange range;
    int preparedChannels=0;
};
} // namespace synthcat::dynamics
