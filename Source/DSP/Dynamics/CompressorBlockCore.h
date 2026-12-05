#pragma once
#include "CompressorMixCore.h"
#include "CompressorHistory.h"
#include "CompressorLookahead.h"

namespace synthcat::dynamics {
// Single processing owner. The host chain, not this adapter, owns warm bypass.
class CompressorBlockCore {
public:
    static constexpr int maxBlockSize = 2048;
    bool prepare(double fs, int channels, CompressorSettings settings = {},
                 double rmsMs = 30.0, CompressorMixSettings mix = {}, int lookaheadSamples = 0) noexcept {
        preparedChannels = 0;
        history.prepare(fs);
        if (!std::isfinite(fs) || fs < 8000 || fs > 384000 || (channels != 1 && channels != 2)) return false;
        if (lookaheadSamples > CompressorLookahead::samplesFor(fs,20.) || !programmeDelay.prepare(lookaheadSamples)) return false;
        core.prepare(fs, settings, rmsMs, mix);
        minimumGain = {1.0,1.0};
        preparedChannels = channels;
        return true;
    }
    void reset() noexcept { if (preparedChannels) { core.reset(); programmeDelay.reset(); } minimumGain = {1.0,1.0}; history.reset(); }
    bool readHistory(CompressorHistory::Snapshot& out, bool reusePrevious = false) const noexcept { return history.read(out,reusePrevious); }
    StereoGain lastMinimumGain() const noexcept { return minimumGain; }
    CompressorDetectorLevels lastDetectorLevels() const noexcept {return core.lastDetectorLevels();}
    void setTargets(CompressorSettings settings, CompressorMixSettings mix) noexcept {
        if (!preparedChannels) return;
        core.setDynamicsTargets(settings); core.setTargets(mix);
    }
    int latencySamples() const noexcept { return preparedChannels ? programmeDelay.latencySamples() : 0; }
    // Reject invalid calls without advancing state or writing buffers. Distinct,
    // nonoverlapping planar buffers of at least count samples are a caller precondition.
    bool process(float* const* channels, int channelCount, int count) noexcept {
        return processWithDetector(channels,channelCount,count,[](int,float l,float r) noexcept
        { return std::array<double,2>{l,r}; });
    }
    // Detector provider is invoked once per frame, before overwriting programme.
    template<class Detector>
    bool processWithDetector(float* const* channels, int channelCount, int count, Detector&& detector) noexcept {
        if (!preparedChannels || channelCount != preparedChannels || count < 0 || count > maxBlockSize) return false;
        if (count == 0) return true;
        if (!channels || !channels[0] || (channelCount == 2 && (!channels[1] || channels[0] == channels[1]))) return false;
        minimumGain = {1.0,1.0};
        core.beginDetectorSegment();
        auto* l = channels[0];
        if (channelCount == 1) {
            for (int i=0; i<count; ++i) {
                const auto key=detector(i,l[i],l[i]);
                const auto dry=programmeDelay.process(l[i],l[i]);
                const auto y=core.process(dry[0],dry[0],key[0],key[1]);
                history.push(dry[0],dry[0],y.left,y.left,y.wetGain); l[i] = y.left; observe(y.wetGain);
            }
        } else {
            auto* r = channels[1];
            for (int i=0; i<count; ++i) {
                const auto key=detector(i,l[i],r[i]);
                const auto dry=programmeDelay.process(l[i],r[i]);
                const auto y=core.process(dry[0],dry[1],key[0],key[1]);
                history.push(dry[0],dry[1],y.left,y.right,y.wetGain); l[i] = y.left; r[i] = y.right; observe(y.wetGain);
            }
        }
        return true;
    }
private:
    void observe(StereoGain g) noexcept {
        minimumGain.left = std::min(minimumGain.left,g.left);
        minimumGain.right = std::min(minimumGain.right,g.right);
    }
    StereoGain minimumGain{1.0,1.0};
    CompressorHistory history;
    CompressorMixCore core;
    CompressorLookahead programmeDelay;
    int preparedChannels = 0;
};
} // namespace synthcat::dynamics
