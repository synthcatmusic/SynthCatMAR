#pragma once

#include "../Chain/ProcessingModule.h"
#include "GuardedLimiterEngine.h"
#include <cmath>

namespace synthcat::dsp
{
    // Phase 6.5a candidate: a ProcessingModule adapter, not registered in
    // SynthCatProcessor yet. The chain owns the latency-aligned warm bypass.
    // Fixed settings until prepare; no parameter polling or reconfiguration
    // on the audio thread. Large object: construct on the heap.
    class LimiterModule final : public ProcessingModule
    {
    public:
        static constexpr unsigned guardBlock=256;
        static constexpr double lookaheadMs=5.,ceilingDb=-1.,releaseMs=150.,marginDb=.2;
        static constexpr double stereoLink=1.;

        void prepare(double sampleRate,int,int numChannels) override
        {
            ready=false;
            if(!std::isfinite(sampleRate)||sampleRate<44100.||sampleRate>192000.
               ||numChannels<1||numChannels>2)return;
            GuardedLimiterEngine::Config c;
            c.limiter.sampleRate=sampleRate;
            c.limiter.channels=static_cast<unsigned>(numChannels);
            c.limiter.lookahead=static_cast<unsigned>(std::llround(sampleRate*lookaheadMs/1000.));
            c.limiter.ceilingDb=ceilingDb;
            c.limiter.releaseMs=releaseMs;
            c.limiter.stereoLink=stereoLink;
            c.guardBlock=guardBlock;
            c.marginDb=marginDb;
            ready=engine.prepare(c);
            preparedChannels=numChannels;
        }
        void reset() noexcept override {if(ready)engine.reset();}
        bool isReady() const noexcept {return ready;}
        int getLatencySamples() const noexcept override
        {return ready?static_cast<int>(engine.latencySamples()):0;}
        double reconstructionTarget() const noexcept
        {return ready?engine.reconstructionTarget():0.;}

        void process(float* const* channels,int numChannels,int numSamples) noexcept override
        {
            // Unsupported prepare is explicit to the future host adapter:
            // passthrough with zero delay, protection unavailable.
            if(!ready||numChannels!=preparedChannels||numSamples<=0)return;
            for(int i=0;i<numSamples;++i)
            {
                const auto f=engine.process(channels[0][i],numChannels==2?channels[1][i]:0.f);
                channels[0][i]=f.audio[0];
                if(numChannels==2)channels[1][i]=f.audio[1];
            }
        }
    private:
        GuardedLimiterEngine engine;
        int preparedChannels=0;
        bool ready=false;
    };
}
