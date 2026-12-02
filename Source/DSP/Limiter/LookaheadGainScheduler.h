#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dsp
{
    // Gain ceiling scheduler, independent of how caps are derived.
    // For input cap c[n] in [0,1], output g[n] belongs to sample n-L.
    // The minimum of the latest L+1 caps is averaged over L+1 frames.
    // Every contributing minimum is <= c[n-L]. Explicit cap clamp also
    // protects that invariant against finite-precision accumulator drift.
    // This is NOT a guarantee on interpolated output waveform peaks.
    class LookaheadGainScheduler final
    {
    public:
        static constexpr unsigned maxLookahead=4096;
        static constexpr unsigned leafCount=8192;
        static_assert(leafCount>=maxLookahead+1,"tree capacity");
        struct Frame { double gain=1.; bool valid=false; };

        bool prepare(unsigned samples) noexcept
        {
            if(samples>maxLookahead)return false;
            length=samples+1;
            // Smallest power of two >= length; unused leaves stay at unity.
            leaves=1;while(leaves<length)leaves*=2;
            reset();return true;
        }
        void reset() noexcept
        {
            tree.fill(1.);minima.fill(1.);
            pos=0;seen=0;sum=static_cast<double>(length);correction=0.;
        }
        unsigned lookaheadSamples()const noexcept{return length-1;}

        Frame process(double cap) noexcept
        {
            cap=std::isfinite(cap)?std::clamp(cap,0.,1.):0.;
            unsigned node=leaves+pos;
            // If this unity leaf is unchanged, every ancestor is already
            // correct. Preserve the original update path for non-unity caps.
            if(cap!=1. || tree[node]!=1.)
            {
                tree[node]=cap;
                while(node>1)
                {
                    node/=2;tree[node]=std::min(tree[2*node],tree[2*node+1]);
                }
            }
            const double delta=tree[1]-minima[pos];
            minima[pos]=tree[1];
            // Compensated sum of changes to the rectangular moving average.
            const double y=delta-correction;
            const double t=sum+y;
            correction=(t-sum)-y;
            sum=t;
            if(++pos==length)pos=0;
            const double delayedCap=tree[leaves+pos];
            if(seen<length)++seen;
            return {std::clamp(sum/static_cast<double>(length),0.,delayedCap),
                    seen==length};
        }
    private:
        std::array<double,2*leafCount> tree{};
        std::array<double,maxLookahead+1> minima{};
        unsigned length=1,leaves=1,pos=0,seen=0;
        double sum=1.,correction=0.;
    };
}
