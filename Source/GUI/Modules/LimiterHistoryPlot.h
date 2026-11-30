#pragma once
#include "../../DSP/Limiter/LimiterHistory.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::gui
{
    // Message-thread-only peak-preserving display aggregation. Empty leading
    // columns are not silence. A mixed column is never presented as wet GR.
    class LimiterHistoryPlot final
    {
    public:
        static constexpr unsigned maxColumns=1024,wetFlag=1u;
        struct Column
        {
            float input=0.f,output=0.f,ceilingMin=1.f,ceilingMax=0.f;
            float totalGain=1.f,guardGain=1.f;
            unsigned flags=0;
            bool present=false;
            bool wet() const noexcept {return present&&flags==wetFlag;}
        };
        std::array<Column,maxColumns> columns{};
        unsigned count=0;
        double seconds=0.;
        float windowMinGain=1.f;
        bool hasWet=false;

        void update(const dsp::LimiterHistory::Snapshot& snapshot,unsigned requestedSeconds,unsigned pixels) noexcept
        {
            count=0;seconds=0.;windowMinGain=1.f;hasWet=false;
            if(!std::isfinite(snapshot.secondsPerBin)||snapshot.secondsPerBin<.004||snapshot.secondsPerBin>.006
               ||pixels==0||snapshot.count==0||snapshot.count>dsp::LimiterHistory::capacity)return;
            const unsigned duration=requestedSeconds==1||requestedSeconds==10?requestedSeconds:3;
            const auto window=std::min(dsp::LimiterHistory::capacity,
                static_cast<unsigned>(std::ceil(duration/snapshot.secondsPerBin)));
            count=std::min({maxColumns,pixels,window});
            seconds=window*snapshot.secondsPerBin;
            std::fill_n(columns.begin(),count,Column{});
            const auto visible=std::min(window,snapshot.count);
            for(unsigned i=0;i<visible;++i)
            {
                const auto& b=snapshot.bins[snapshot.count-visible+i];
                // Right-align the newest bin and distribute all older bins
                // over equal-duration columns, preserving extrema.
                const auto col=count-1-(visible-1-i)*count/window;
                auto& v=columns[col];
                v.present=true;v.flags|=b.flags;
                v.input=std::max(v.input,b.inputPeak);v.output=std::max(v.output,b.outputPeak);
                v.ceilingMin=std::min(v.ceilingMin,b.ceilingMin);v.ceilingMax=std::max(v.ceilingMax,b.ceilingMax);
                v.totalGain=std::min(v.totalGain,b.totalGain);v.guardGain=std::min(v.guardGain,b.guardGain);
                if(b.flags==wetFlag){hasWet=true;windowMinGain=std::min(windowMinGain,b.totalGain);}
            }
        }
    };
}
