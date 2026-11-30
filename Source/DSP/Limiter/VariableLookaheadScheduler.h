#pragma once
#include "LookaheadGainScheduler.h"
#include <array>
#include <algorithm>
#include <cmath>

namespace synthcat::dsp
{
    // Continuously warm fixed-window bank. Each lane retains the original
    // validated rectangular-minimum/average attack. All lanes are aligned
    // to the maximum lookahead before convex interpolation.
    // Allocate on the heap during prepare; no allocation or waits in process/reset.
    class VariableLookaheadScheduler final
    {
    public:
        static constexpr std::array<double,6> anchorsMs{0.,1.,2.,5.,10.,20.};
        static constexpr unsigned lanes=static_cast<unsigned>(anchorsMs.size());
        using Frame=LookaheadGainScheduler::Frame;
        bool prepare(double rate) noexcept
        {
            if(!std::isfinite(rate)||rate<44100.||rate>192000.)return false;
            reserve=static_cast<unsigned>(std::llround(rate*.020));
            for(unsigned k=0;k<lanes;++k)
            {
                const auto l=static_cast<unsigned>(std::llround(rate*anchorsMs[k]/1000.));
                if(!scheduler[k].prepare(l))return false;
                padding[k]=reserve-l;
            }
            prepared=true;reset();return true;
        }
        void reset() noexcept
        {
            for(unsigned k=0;k<lanes;++k)
            {
                scheduler[k].reset();
                std::fill_n(delay[k].begin(),padding[k]+1,1.);
                pos[k]=0;
            }
            seen=0;
        }
        unsigned lookaheadSamples()const noexcept{return prepared?reserve:0;}
        Frame process(double cap,double ms) noexcept
        {
            if(!prepared)return {};
            std::array<double,lanes> aligned{};
            for(unsigned k=0;k<lanes;++k)
            {
                auto& w=pos[k];
                delay[k][w]=scheduler[k].process(cap).gain;
                if(++w==padding[k]+1)w=0;
                aligned[k]=delay[k][w];
            }
            ms=std::isfinite(ms)?std::clamp(ms,0.,20.):5.;
            unsigned lo=0;
            while(lo+1<lanes-1&&ms>anchorsMs[lo+1])++lo;
            const double w=(ms-anchorsMs[lo])/(anchorsMs[lo+1]-anchorsMs[lo]);
            const double a=aligned[lo],b=aligned[lo+1];
            // Exact endpoints and bounded roundoff: each aligned lane
            // already obeys the same delayed cap.
            const double gain=w==0.?a:w==1.?b:std::clamp(a+(b-a)*w,std::min(a,b),std::max(a,b));
            if(seen<reserve){++seen;return {gain,false};}
            return {gain,true};
        }
    private:
        std::array<LookaheadGainScheduler,lanes> scheduler{};
        std::array<std::array<double,LookaheadGainScheduler::maxLookahead+1>,lanes> delay{};
        std::array<unsigned,lanes> pos{},padding{};
        unsigned reserve=0,seen=0;
        bool prepared=false;
    };
}
