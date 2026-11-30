#pragma once

#include "../Chain/ProcessingModule.h"
#include "GuardedLimiterEngine.h"
#include "LimiterHistory.h"
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <limits>

namespace synthcat::dsp
{
    // Phase 6.5b candidate: final module in SynthCatProcessor.
    // The chain owns the latency-aligned warm bypass.
    // Fixed timing; drive, trim, ceiling, release and stereo link read per chunk.
    // No detector/guard coefficient reconfiguration on the audio thread. Large object: construct on the heap.
    class LimiterModule final : public ProcessingModule
    {
    public:
        static constexpr unsigned guardBlock=256;
        static constexpr double lookaheadMs=5.,ceilingDb=-1.,releaseMs=150.,marginDb=.2;
        static constexpr double stereoLink=1.;

        explicit LimiterModule(const std::atomic<float>* drive=nullptr,
                               const std::atomic<float>* trim=nullptr,
                               const std::atomic<float>* ceilingParam=nullptr,
                               const std::atomic<float>* releaseParam=nullptr,
                               const std::atomic<float>* linkParam=nullptr,
                               const std::atomic<float>* lookaheadParam=nullptr) noexcept
            : driveDb(drive),trimDb(trim),ceilingDbParam(ceilingParam),
              releaseMsParam(releaseParam),linkPercentParam(linkParam),lookaheadMsParam(lookaheadParam) {}
        bool readHistory(LimiterHistory::Snapshot& snapshot) const noexcept
        {return history.read(snapshot);}

        void prepare(double sampleRate,int,int numChannels) override
        {
            ready=false;
            history.prepare(sampleRate);
            if(!std::isfinite(sampleRate)||sampleRate<44100.||sampleRate>192000.
               ||numChannels<1||numChannels>2)return;
            GuardedLimiterEngine::Config c;
            c.limiter.sampleRate=sampleRate;
            c.limiter.channels=static_cast<unsigned>(numChannels);
            c.limiter.lookahead=static_cast<unsigned>(std::llround(sampleRate*.020));
            c.limiter.variableLookahead=true;
            c.limiter.ceilingDb=plain(ceilingDbParam,-24.f,0.f,static_cast<float>(ceilingDb));
            c.limiter.releaseMs=plain(releaseMsParam,5.f,2000.f,static_cast<float>(releaseMs));
            c.limiter.stereoLink=.01*plain(linkPercentParam,0.f,100.f,100.f);
            c.guardBlock=guardBlock;
            c.marginDb=marginDb;
            ready=engine.prepare(c);
            preparedChannels=numChannels;
            driveGain.reset(sampleRate,.02);
            trimGain.reset(sampleRate,.02);
            ceilingGain.reset(sampleRate,.02);
            lookaheadControl.reset(sampleRate,.02);
            reset();
        }
        void reset() noexcept override
        {
            history.reset();
            if(!ready)return;
            updateRecovery();
            engine.reset();inputDelay.fill(0.f);pos=0;
            driveGain.setCurrentAndTargetValue(target(driveDb,0.f,24.f));
            trimGain.setCurrentAndTargetValue(target(trimDb,-24.f,0.f));
            ceilingGain.setCurrentAndTargetValue(ceilingTarget());
            lookaheadControl.setCurrentAndTargetValue(lookaheadTarget());
        }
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
            driveGain.setTargetValue(target(driveDb,0.f,24.f));
            trimGain.setTargetValue(target(trimDb,-24.f,0.f));
            ceilingGain.setTargetValue(ceilingTarget());
            lookaheadControl.setTargetValue(lookaheadTarget());
            updateRecovery();
            for(int i=0;i<numSamples;++i)
            {
                const auto g=driveGain.getNextValue();
                const float l=driven(channels[0][i],g);
                const float r=numChannels==2?driven(channels[1][i],g):0.f;
                inputDelay[pos]=std::max(std::abs(l),std::abs(r));
                if(++pos==engine.latencySamples()+1)pos=0;
                const double requested=ceilingGain.getNextValue();
                float cap=static_cast<float>(requested);
                if(static_cast<double>(cap)>requested)cap=std::nextafter(cap,0.f);
                const auto f=engine.process(l,r,trimGain.getNextValue(),cap,lookaheadControl.getNextValue());
                channels[0][i]=f.audio[0];
                if(numChannels==2)channels[1][i]=f.audio[1];
                if(f.valid)
                    history.push(inputDelay[pos],std::max(std::abs(f.audio[0]),std::abs(f.audio[1])),
                                 std::min(f.limiterGain[0],f.limiterGain[1]),f.guardGain,
                                 std::min(f.totalGain[0],f.totalGain[1]));
            }
        }
    private:
        static float plain(const std::atomic<float>* p,float lo,float hi,float fallback) noexcept
        {
            const float v=p?p->load(std::memory_order_relaxed):fallback;
            return std::isfinite(v)?std::clamp(v,lo,hi):fallback;
        }
        double lookaheadTarget() const noexcept
        {return plain(lookaheadMsParam,0.f,20.f,static_cast<float>(lookaheadMs));}
        double ceilingTarget() const noexcept
        {return std::pow(10.,plain(ceilingDbParam,-24.f,0.f,static_cast<float>(ceilingDb))/20.);}
        void updateRecovery() noexcept
        {
            engine.setRecovery(plain(releaseMsParam,5.f,2000.f,static_cast<float>(releaseMs)),
                               .01*plain(linkPercentParam,0.f,100.f,100.f));
        }
        static float target(const std::atomic<float>* p,float lo,float hi) noexcept
        {
            const float v=p?p->load(std::memory_order_relaxed):0.f;
            return juce::Decibels::decibelsToGain(std::isfinite(v)?std::clamp(v,lo,hi):0.f);
        }
        static float driven(float x,float gain) noexcept
        {
            if(!std::isfinite(x))return 0.f;
            constexpr auto m=static_cast<double>(std::numeric_limits<float>::max());
            return static_cast<float>(std::clamp(static_cast<double>(x)*gain,-m,m));
        }
        const std::atomic<float>* driveDb;
        const std::atomic<float>* trimDb;
        const std::atomic<float>* ceilingDbParam;
        const std::atomic<float>* releaseMsParam;
        const std::atomic<float>* linkPercentParam;
        const std::atomic<float>* lookaheadMsParam;
        juce::SmoothedValue<float,juce::ValueSmoothingTypes::Multiplicative> driveGain,trimGain;
        juce::SmoothedValue<double,juce::ValueSmoothingTypes::Linear> ceilingGain,lookaheadControl;
        GuardedLimiterEngine engine;
        LimiterHistory history;
        std::array<float,GuardedLimiterEngine::maxLatency+1> inputDelay{};
        unsigned pos=0;
        int preparedChannels=0;
        bool ready=false;
    };
}
