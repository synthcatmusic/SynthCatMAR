#pragma once
#include "../Sidechain/SidechainHistory.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dynamics
{
    // One owner. Blend detector magnitudes, never signed waveforms or programme.
    // INTERNAL=0, PRE=1, EXTERNAL=2. A missing sample uses local input immediately.
    // A valid silent key remains silent. No lookahead or change in programme latency.
    class CompressorDetectorSource final
    {
    public:
        void prepare(double fs,unsigned source) noexcept
        {
            fs=std::isfinite(fs)?std::clamp(fs,8000.,384000.):48000.;
            length=static_cast<unsigned>(std::round(fs*.020));
            reset(source);
        }
        void reset(unsigned source) noexcept
        {
            target=source<3?source:0;
            weights={}; weights[target]=1.; start=weights; remaining=0;
        }
        void setTarget(unsigned source) noexcept
        {
            source=source<3?source:0;
            if(source==target)return;
            start=weights;target=source;remaining=length;
        }
        template<class Pre,class External>
        std::array<double,2> next(float l,float r,int channels,Pre&& pre,External&& external) noexcept
        {
            if(remaining)
            {
                --remaining;
                const double t=1.-double(remaining)/double(length);
                for(unsigned j=0;j<3;++j)weights[j]=(1.-t)*start[j]+(j==target?t:0.);
            }
            // Exact original detection path; no sidechain reads in steady INTERNAL.
            if(weights[0]==1.)return {l,r};
            const std::array<double,2> local{magnitude(l),magnitude(r)};
            auto result=std::array<double,2>{weights[0]*local[0],weights[0]*local[1]};
            const auto add=[&](dsp::SidechainHistory::Sample s,double w)
            {
                auto k=local;
                if(s.channels==1||s.channels==2)
                {
                    k={magnitude(s.left),magnitude(s.right)};
                    if(channels==1)k[0]=k[1]=std::max(k[0],k[1]);
                }
                result[0]+=w*k[0];result[1]+=w*k[1];
            };
            if(weights[1]>0.)add(pre(),weights[1]);
            if(weights[2]>0.)add(external(),weights[2]);
            return result;
        }
    private:
        static double magnitude(float x) noexcept {return std::isfinite(x)?std::min(std::abs(double(x)),1.e6):0.;}
        std::array<double,3> weights{1.,0.,0.},start{1.,0.,0.};
        unsigned target=0,length=960,remaining=0;
    };
}
