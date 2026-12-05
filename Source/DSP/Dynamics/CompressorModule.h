#pragma once
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../../Parameters.h"
#include "../Chain/ProcessingModule.h"
#include "../Chain/ModuleChain.h"
#include "CompressorBlockCore.h"
#include "CompressorLookaheadStatus.h"
#include "CompressorTelemetry.h"
#include "CompressorDetectorSource.h"

namespace synthcat::dsp
{
    // One instance owned by ModuleChain. The chain owns its warm bypass ramp.
    class CompressorModule final : public ProcessingModule
    {
    public:
        explicit CompressorModule (juce::AudioProcessorValueTreeState& state) noexcept
        {
            namespace id = synthcat::params::id;
            threshold = state.getRawParameterValue (id::compressorThreshold);
            ratio = state.getRawParameterValue (id::compressorRatio);
            knee = state.getRawParameterValue (id::compressorKnee);
            attack = state.getRawParameterValue (id::compressorAttack);
            release = state.getRawParameterValue (id::compressorRelease);
            makeup = state.getRawParameterValue (id::compressorMakeup);
            mix = state.getRawParameterValue (id::compressorMix);
            stereoLink = state.getRawParameterValue (id::compressorStereoLink);
            detector = state.getRawParameterValue (id::compressorDetector);
            detectorSource = state.getRawParameterValue (id::compressorDetectorSource);
            hpEnabled=state.getRawParameterValue(id::compressorScHpEnabled);
            lpEnabled=state.getRawParameterValue(id::compressorScLpEnabled);
            hpHz=state.getRawParameterValue(id::compressorScHpHz);
            lpHz=state.getRawParameterValue(id::compressorScLpHz);
            autoRelease=state.getRawParameterValue(id::compressorAutoRelease);
            lookahead=state.getRawParameterValue(id::compressorLookahead);
            style=state.getRawParameterValue(id::compressorStyle);
        }

        void prepare (double sampleRate, int maxBlockSize, int channels) override
        {
            invalidateTelemetry();
            static_assert (ModuleChain::kMaxChunk <= dynamics::CompressorBlockCore::maxBlockSize);
            activeLookahead.invalidate();
            const int requested=dynamics::CompressorLookaheadStatus::requestedTenths(read(lookahead,0));
            const int samples=dynamics::CompressorLookahead::samplesFor(sampleRate,requested*.1);
            ready = maxBlockSize > 0 && maxBlockSize <= dynamics::CompressorBlockCore::maxBlockSize
                 && block.prepare (sampleRate, channels, curve(), 30.0, mixTargets(),samples);
            if(ready)activeLookahead.publish(requested,block.latencySamples());
            sourceBlend.prepare(sampleRate, source(),filterTargets());
        }
        void reset() noexcept override
        {
            invalidateTelemetry();
            if (ready)
            {
                block.setTargets (curve(), mixTargets());
                block.reset();
                sourceBlend.setFilterTargets(filterTargets());sourceBlend.reset(source());
            }
        }
        int getLatencySamples() const noexcept override { return ready?block.latencySamples():0; }
        dynamics::CompressorLookaheadStatus lookaheadStatus() const noexcept {return activeLookahead.read();}
        void process (float* const* channels, int numChannels, int numSamples) noexcept override
        {
            if (!ready || numSamples <= 0) return;
            block.setTargets (curve(), mixTargets());
            sourceBlend.setFilterTargets(filterTargets());
            if (block.processWithDetector(channels,numChannels,numSamples,[&](int,float l,float r) noexcept {return sourceBlend.nextLocal(l,r);}))
                publishTelemetry();
            else invalidateTelemetry();
        }

        bool usesSidechain() const noexcept override { return true; }
        void processWithSidechain(float* const* channels,int numChannels,int numSamples,
                                  const SidechainContext& context) noexcept override
        {
            if(!ready || numSamples<=0) return;
            block.setTargets(curve(),mixTargets());
            sourceBlend.setTarget(source());sourceBlend.setFilterTargets(filterTargets());
            const auto key=[&](int i,float l,float r) noexcept
            {
                return sourceBlend.next(l,r,numChannels,
                    [&](){return context.read(SidechainHistory::Source::pre,i);},
                    [&](){return context.read(SidechainHistory::Source::external,i);});
            };
            if(block.processWithDetector(channels,numChannels,numSamples,key))
                publishTelemetry();
            else invalidateTelemetry();
        }

        bool readTelemetry(dynamics::CompressorTelemetry::Snapshot& out) const noexcept { return telemetry.read(out); }
        bool readDetectorTelemetry(dynamics::CompressorDetectorTelemetry::Snapshot& out) const noexcept {return detectorTelemetry.read(out);}

        bool readHistory(dynamics::CompressorHistory::Snapshot& out, bool reusePrevious = false) const noexcept { return block.readHistory(out,reusePrevious); }

    private:
        void publishTelemetry() noexcept {
            detectorTelemetry.publish(block.lastDetectorLevels());
            telemetry.publish(block.lastMinimumGain());
        }
        void invalidateTelemetry() noexcept {telemetry.invalidate();detectorTelemetry.invalidate();}
        static_assert (std::atomic<float>::is_always_lock_free, "APVTS values must be lock-free");
        static float read (const std::atomic<float>* p, float fallback) noexcept
        {
            const float x = p ? p->load (std::memory_order_relaxed) : fallback;
            return std::isfinite (x) ? x : fallback;
        }
        dynamics::CompressorSettings curve() const noexcept
        {
            return { read (threshold, -18), read (ratio, 2), read (knee, 6),
                     read (attack, 10), read (release, 100),read(autoRelease,0)>=.5f?1.:0.,dynamics::compressorStyleFromChoice(read(style,0)) };
        }
        dynamics::CompressorMixSettings mixTargets() const noexcept
        {
            return { read (makeup, 0), read (mix, 100) / 100.0,
                     read (stereoLink, 100) / 100.0,
                     read (detector, 0) >= .5f ? dynamics::DetectorMode::RMS : dynamics::DetectorMode::Peak };
        }
        const std::atomic<float>* threshold = nullptr;
        const std::atomic<float>* ratio = nullptr;
        const std::atomic<float>* knee = nullptr;
        const std::atomic<float>* attack = nullptr;
        const std::atomic<float>* release = nullptr;
        const std::atomic<float>* autoRelease=nullptr,*lookahead=nullptr,*style=nullptr;
        dynamics::CompressorLookaheadPublication activeLookahead;
        const std::atomic<float>* makeup = nullptr;
        const std::atomic<float>* mix = nullptr;
        const std::atomic<float>* stereoLink = nullptr;
        const std::atomic<float>* detector = nullptr;
        const std::atomic<float>* detectorSource = nullptr;
        const std::atomic<float>* hpEnabled=nullptr,*lpEnabled=nullptr,*hpHz=nullptr,*lpHz=nullptr;
        dynamics::SidechainFilterSettings filterTargets() const noexcept {
            return {read(hpEnabled,0)>=.5f,read(lpEnabled,0)>=.5f,read(hpHz,80),read(lpHz,12000)};
        }
        dynamics::CompressorDetectorSource sourceBlend;
        unsigned source() const noexcept
        {
            const float v=read(detectorSource,0.f);
            return v>=1.5f?2u:v>=.5f?1u:0u;
        }
        dynamics::CompressorBlockCore block;
        dynamics::CompressorTelemetry telemetry;
        dynamics::CompressorDetectorTelemetry detectorTelemetry;
        bool ready = false;
    };
}
