#pragma once

#include "LimiterEngine.h"
#include "StreamingOutputPeakGuard.h"
#include <array>
#include <cmath>

namespace synthcat::dsp
{
    // Standalone candidate for final limiter stage. The protection target
    // is the specified finite FIR grid, NOT ideal continuous reconstruction.
    // Fixed configuration per prepare, quiescent reset, audio-thread ownership.
    class GuardedLimiterEngine final
    {
    public:
        struct Config
        {
            LimiterEngine::Config limiter{};
            unsigned guardBlock=256;
            double marginDb=.2;
        };
        struct Frame
        {
            std::array<float,2> audio{};
            std::array<double,2> limiterGain{1.,1.};
            double guardGain=1.;
            std::array<double,2> totalGain{1.,1.};
            bool valid=false;
            float ceiling=0.f; // delayed request associated with emitted frame
        };
        static constexpr unsigned maxLatency=LimiterEngine::maxLatency+
                                              StreamingOutputPeakGuard::maxDelay;
        bool prepare(Config c) noexcept
        {
            // Validate guard options first; all remaining limiter validation
            // is transactional in LimiterEngine. Its legal ceiling is >= .063.
            if((c.guardBlock!=128&&c.guardBlock!=256&&c.guardBlock!=512&&c.guardBlock!=1024)
               ||!std::isfinite(c.marginDb)||c.marginDb<0.||c.marginDb>3.)return false;
            if(!limiter.prepare(c.limiter))return false;
            if(!guard.prepare(c.limiter.channels,c.guardBlock,limiter.sampleCeiling(),c.marginDb))
            {
                prepared=false;return false; // unreachable for validated configuration
            }
            prepared=true;
            reset();
            return true;
        }
        void reset() noexcept
        {
            limiter.reset();guard.reset();
            for(auto& g:gainDelay)g={1.,1.};
            ceilingDelay.fill(limiter.sampleCeiling());
            pos=0;
        }
        unsigned latencySamples()const noexcept
        {return prepared?limiter.latencySamples()+guard.latencySamples():0;}
        double reconstructionTarget()const noexcept{return prepared?guard.target():0.;}

        bool setRecovery(double releaseMs,double stereoLink) noexcept
        {return prepared&&limiter.setRecovery(releaseMs,stereoLink);}

        Frame process(float left,float right=0.f,double trim=1.,float frameCeiling=0.f,
                      double lookaheadMs=5.) noexcept
        {
            if(!prepared)return {};
            const auto limited=limiter.process(left,right,frameCeiling,lookaheadMs);
            // Do not feed leading invalid silence to guard. Its window
            // origin is aligned to the first real limited frame.
            if(!limited.valid)return {};
            gainDelay[pos]=limited.gain;
            ceilingDelay[pos]=limited.ceiling;
            if(++pos==guard.latencySamples()+1)pos=0;
            // Final output trim is deliberately before reconstruction. Its
            // modulation is included in the guard's actual input waveform.
            const double t=std::isfinite(trim)?std::clamp(trim,0.,1.):1.;
            const auto corrected=guard.process(static_cast<float>(limited.audio[0]*t),
                                               static_cast<float>(limited.audio[1]*t),limited.ceiling);
            if(!corrected.valid)return {};
            Frame out;
            out.valid=true;out.audio=corrected.audio;out.ceiling=ceilingDelay[pos];
            out.limiterGain=gainDelay[pos];out.guardGain=corrected.gain;
            for(unsigned ch=0;ch<2;++ch)
                out.totalGain[ch]=out.limiterGain[ch]*out.guardGain;
            return out;
        }
    private:
        LimiterEngine limiter;
        StreamingOutputPeakGuard guard;
        std::array<std::array<double,2>,StreamingOutputPeakGuard::maxDelay+1> gainDelay{};
        std::array<float,StreamingOutputPeakGuard::maxDelay+1> ceilingDelay{};
        unsigned pos=0;
        bool prepared=false;
    };
}
