#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dsp
{
    // Post-lookahead recovery and stereo linking of scalar gain caps.
    // The returned gains never exceed their respective input caps. This
    // property alone does not bound reconstructed output waveform peaks.
    class LimiterGainEnvelope final
    {
    public:
        struct Frame
        {
            std::array<double,2> gain{0.,0.};
            // Linear fractional reduction; convert to dB outside processing.
            std::array<double,2> reduction{1.,1.};
        };

        // Prepare establishes sample rate. Recovery targets may be updated by
        // the audio owner without resetting either independent envelope.
        bool prepare(double rate,double releaseMs,double stereoLink) noexcept
        {
            if(!std::isfinite(rate)||rate<44100.||rate>192000.||
               !std::isfinite(releaseMs)||releaseMs<5.||releaseMs>2000.||
               !std::isfinite(stereoLink)||stereoLink<0.||stereoLink>1.)
                return false;
            sampleRate=rate;
            rampLength=static_cast<unsigned>(std::llround(rate*.02));
            requestedRelease=releaseMs;
            alphaTarget=-std::expm1(-1000./(rate*releaseMs));
            linkTarget=stereoLink;
            prepared=true;
            reset();
            return true;
        }

        // At most one expm1 on a changed release request, outside the
        // per-frame loop. Repeated identical requests do not restart ramps.
        bool setRecovery(double releaseMs,double stereoLink) noexcept
        {
            if(!prepared||!std::isfinite(releaseMs)||releaseMs<5.||releaseMs>2000.
               ||!std::isfinite(stereoLink)||stereoLink<0.||stereoLink>1.)return false;
            if(releaseMs!=requestedRelease)
            {
                requestedRelease=releaseMs;
                alphaTarget=-std::expm1(-1000./(sampleRate*releaseMs));
                alphaStep=(alphaTarget-alpha)/rampLength;alphaRemaining=rampLength;
            }
            if(stereoLink!=linkTarget)
            {
                linkTarget=stereoLink;
                linkStep=(linkTarget-link)/rampLength;linkRemaining=rampLength;
            }
            return true;
        }
        void reset() noexcept
        {
            independent={1.,1.};
            alpha=alphaTarget;link=linkTarget;
            alphaRemaining=linkRemaining=0;
        }

        Frame process(double leftCap,double rightCap) noexcept
        {
            if(!prepared)return {};
            if(alphaRemaining!=0)
            {
                if(--alphaRemaining==0)alpha=alphaTarget;
                else alpha=std::clamp(alpha+alphaStep,0.,1.);
            }
            if(linkRemaining!=0)
            {
                if(--linkRemaining==0)link=linkTarget;
                else link=std::clamp(link+linkStep,0.,1.);
            }
            const std::array<double,2> caps{sanitise(leftCap),sanitise(rightCap)};
            for(unsigned ch=0;ch<2;++ch)
            {
                auto& g=independent[ch];
                const double c=caps[ch];
                // Immediate attack to a tighter cap; one-pole recovery
                // towards the current cap. No extra attack lag or overshoot.
                g=c<=g?c:std::clamp(g+alpha*(c-g),0.,c);
            }
            const double shared=std::min(independent[0],independent[1]);
            Frame f;
            for(unsigned ch=0;ch<2;++ch)
            {
                const double own=independent[ch];
                // Exact endpoints. Linked reduction is not fed back into the
                // independent envelopes, avoiding cumulative cross-channel
                // pumping solely from repeatedly applying partial link.
                const double g=link==1.?shared:link==0.?own:own+link*(shared-own);
                f.gain[ch]=std::clamp(g,0.,caps[ch]);
                f.reduction[ch]=1.-f.gain[ch];
            }
            return f;
        }
    private:
        static double sanitise(double x) noexcept
        {return std::isfinite(x)?std::clamp(x,0.,1.):0.;}
        std::array<double,2> independent{1.,1.};
        double alpha=0.,link=1.,sampleRate=48000.,requestedRelease=150.;
        double alphaTarget=0.,linkTarget=1.,alphaStep=0.,linkStep=0.;
        unsigned rampLength=1,alphaRemaining=0,linkRemaining=0;
        bool prepared=false;
    };
}
