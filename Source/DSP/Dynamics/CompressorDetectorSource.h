#pragma once
#include "../Sidechain/SidechainHistory.h"
#include "CompressorFilteredKey.h"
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
        void prepare(double fs,unsigned source,SidechainFilterSettings settings={}) noexcept
        {
            fs=std::isfinite(fs)?std::clamp(fs,8000.,384000.):48000.;
            length=static_cast<unsigned>(std::round(fs*.020));
            filtered.prepare(fs,settings);reset(source);
        }
        void reset(unsigned source) noexcept
        {
            filtered.reset();target=source<3?source:0;
            weights={}; weights[target]=1.; start=weights; remaining=0;
        }
        void setFilterTargets(SidechainFilterSettings settings) noexcept {filtered.setTargets(settings);}
        std::array<double,2> nextLocal(float l,float r) noexcept {
            const auto local=filtered.local(l,r);
            filtered.auxiliary(1,0.,0.,false,local);filtered.auxiliary(2,0.,0.,false,local);
            return local;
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
            // Filter signed waveforms independently before magnitude blending.
            // No extra context reads for zero-weight sources. Their states
            // decay with zero input and parameter ramps remain synchronized.
            if(weights[0]==1.)return nextLocal(l,r);
            const auto local=filtered.local(l,r);
            auto result=std::array<double,2>{weights[0]*magnitude(local[0]),weights[0]*magnitude(local[1])};
            const auto add=[&](unsigned index,dsp::SidechainHistory::Sample s,double w)
            {
                const bool available=w>0.&&(s.channels==1||s.channels==2);
                auto k=filtered.auxiliary(index,s.left,s.right,available,local);
                if(w==0.)return;
                k={magnitude(k[0]),magnitude(k[1])};
                if(available&&channels==1)k[0]=k[1]=std::max(k[0],k[1]);
                result[0]+=w*k[0];result[1]+=w*k[1];
            };
            add(1,weights[1]>0.?pre():dsp::SidechainHistory::Sample{},weights[1]);
            add(2,weights[2]>0.?external():dsp::SidechainHistory::Sample{},weights[2]);
            return result;
        }
    private:
        static double magnitude(double x) noexcept {return std::isfinite(x)?std::min(std::abs(x),1.e6):0.;}
        CompressorFilteredKey filtered;
        std::array<double,3> weights{1.,0.,0.},start{1.,0.,0.};
        unsigned target=0,length=960,remaining=0;
    };
}
