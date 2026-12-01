#pragma once

#include "../Chain/ProcessingModule.h"
#include "../Chain/ModuleChain.h"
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
        bool readHistory(LimiterHistory::Snapshot& snapshot, bool reusePrevious=false) const noexcept
        {return history.read(snapshot,reusePrevious);}
        unsigned outputStatus() const noexcept {return status.load(std::memory_order_acquire);}

        void prepare(double sampleRate,int,int numChannels) override
        {
            ready=false;
            status.store(Unavailable,std::memory_order_release);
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
            cachedCount=0;settling=LimiterPeakDetector::flushSamples;
            status.store(ready?Settling:Unavailable,std::memory_order_release);
            if(!ready)return;
            updateRecovery();
            engine.reset();inputDelay.fill(0.f);pos=0;
            driveGain.setCurrentAndTargetValue(target(driveDb,0.f,24.f));
            trimGain.setCurrentAndTargetValue(target(trimDb,-24.f,0.f));
            trimDelay.fill(trimGain.getCurrentValue());trimPos=0;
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
            cachedCount=0;
            if(!ready||numChannels!=preparedChannels||numSamples<=0)return;
            const bool cache=numSamples<=ModuleChain::kMaxChunk;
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
                const float trim=trimGain.getNextValue();
                // Wet trim is applied immediately before the 1040-sample
                // guard. Delay the identical gain to the aligned dry output.
                trimDelay[trimPos]=trim;
                if(++trimPos==trimDelay.size())trimPos=0;
                const auto f=engine.process(l,r,trim,cap,lookaheadControl.getNextValue());
                channels[0][i]=f.audio[0];
                if(numChannels==2)channels[1][i]=f.audio[1];
                if(cache)
                {
                    auto& q=frames[static_cast<unsigned>(i)];
                    q.valid=f.valid;q.trim=trimDelay[trimPos];q.input=inputDelay[pos];
                    q.wet=std::max(std::abs(f.audio[0]),std::abs(f.audio[1]));
                    q.limiter=std::min(f.limiterGain[0],f.limiterGain[1]);q.guard=f.guardGain;
                    q.total=std::min(f.totalGain[0],f.totalGain[1]);q.ceiling=f.ceiling;
                }
            }
            if(cache)cachedCount=numSamples;
        }

        void processAlignedDry(float* const* channels,int numChannels,int numSamples) noexcept override
        {
            if(!ready||cachedCount!=numSamples)return;
            for(int i=0;i<numSamples;++i)
            {
                const float g=frames[static_cast<unsigned>(i)].trim;
                if(g==1.f)continue; // exact unity, including special float values
                for(int ch=0;ch<numChannels;++ch)channels[ch][i]*=g;
            }
        }

        void observeMasterOutput(const float* const* channels,int numChannels,int numSamples,unsigned flags) noexcept override
        {
            if(!ready||cachedCount!=numSamples)
            {
                status.store(Unavailable,std::memory_order_release);return;
            }
            unsigned latest=flags;
            for(int i=0;i<numSamples;++i)
            {
                const auto& q=frames[static_cast<unsigned>(i)];
                if(!q.valid)
                {
                    latest=flags|Settling;settling=LimiterPeakDetector::flushSamples;continue;
                }
                latest=flags;
                // FIR support following bypass/route transitions is not
                // covered by wet-only reconstruction evidence.
                if(flags!=Wet)settling=LimiterPeakDetector::flushSamples;
                else if(settling!=0){latest|=Settling;--settling;}
                const float master=std::max(std::abs(channels[0][i]),
                                            numChannels==2?std::abs(channels[1][i]):0.f);
                history.push(q.input,master,q.limiter,q.guard,q.total,q.wet,q.ceiling,latest);
            }
            status.store(latest,std::memory_order_release);
            cachedCount=0;
        }
    private:
        struct CachedFrame
        {
            double limiter=1.,guard=1.,total=1.;
            float input=0.f,wet=0.f,trim=1.f,ceiling=1.f;
            bool valid=false;
        };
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
        std::array<CachedFrame,ModuleChain::kMaxChunk> frames{};
        std::array<float,2*guardBlock+LimiterPeakDetector::flushSamples+1> trimDelay{};
        std::atomic<unsigned> status{Unavailable};
        unsigned pos=0,trimPos=0,settling=0;
        int cachedCount=0;
        int preparedChannels=0;
        bool ready=false;
    };
}
