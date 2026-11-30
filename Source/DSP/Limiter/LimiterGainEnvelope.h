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

        // Configuration is fixed until the next quiescent prepare. Runtime
        // parameter smoothing/publication belongs to the future host adapter.
        bool prepare(double rate,double releaseMs,double stereoLink) noexcept
        {
            if(!std::isfinite(rate)||rate<44100.||rate>192000.||
               !std::isfinite(releaseMs)||releaseMs<5.||releaseMs>2000.||
               !std::isfinite(stereoLink)||stereoLink<0.||stereoLink>1.)
                return false;
            alpha=-std::expm1(-1000./(rate*releaseMs));
            link=stereoLink;
            prepared=true;
            reset();
            return true;
        }

        void reset() noexcept { independent={1.,1.}; }

        Frame process(double leftCap,double rightCap) noexcept
        {
            if(!prepared)return {};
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
        double alpha=0.,link=1.;
        bool prepared=false;
    };
}
