#pragma once
#include "TransientShaperCore.h"

namespace synthcat::dynamics {
// Single processing owner; host chain owns bypass and block segmentation.
class TransientShaperBlockCore {
public:
    static constexpr int maxBlockSize=2048;
    struct GainRange { double minimumDb=0., maximumDb=0.; };
    bool prepare(double fs,int channels,TransientSettings initial={}) noexcept {
        preparedChannels=0; range={};
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||(channels!=1&&channels!=2))return false;
        core.prepare(fs,initial); preparedChannels=channels;return true;
    }
    void reset() noexcept {if(preparedChannels)core.reset();range={};}
    void setTargets(TransientSettings s) noexcept {if(preparedChannels)core.setTargets(s);}
    static constexpr int latencySamples() noexcept {return 0;}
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
            const auto y=core.process(l[i],r?r[i]:l[i]);
            l[i]=y.left;if(r)r[i]=y.right;
            range.minimumDb=std::min(range.minimumDb,y.gainDb);
            range.maximumDb=std::max(range.maximumDb,y.gainDb);
        }
        return true;
    }
private:
    TransientShaperCore core;
    GainRange range;
    int preparedChannels=0;
};
} // namespace synthcat::dynamics
