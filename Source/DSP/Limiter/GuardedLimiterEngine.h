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
            pos=0;
        }
        unsigned latencySamples()const noexcept
        {return prepared?limiter.latencySamples()+guard.latencySamples():0;}
        double reconstructionTarget()const noexcept{return prepared?guard.target():0.;}

        Frame process(float left,float right=0.f) noexcept
        {
            if(!prepared)return {};
            const auto limited=limiter.process(left,right);
            // Do not feed leading invalid silence to guard. Its window
            // origin is aligned to the first real limited frame.
            if(!limited.valid)return {};
            gainDelay[pos]=limited.gain;
            if(++pos==guard.latencySamples()+1)pos=0;
            const auto corrected=guard.process(limited.audio[0],limited.audio[1]);
            if(!corrected.valid)return {};
            Frame out;
            out.valid=true;out.audio=corrected.audio;
            out.limiterGain=gainDelay[pos];out.guardGain=corrected.gain;
            for(unsigned ch=0;ch<2;++ch)
                out.totalGain[ch]=out.limiterGain[ch]*out.guardGain;
            return out;
        }
    private:
        LimiterEngine limiter;
        StreamingOutputPeakGuard guard;
        std::array<std::array<double,2>,StreamingOutputPeakGuard::maxDelay+1> gainDelay{};
        unsigned pos=0;
        bool prepared=false;
    };
}
