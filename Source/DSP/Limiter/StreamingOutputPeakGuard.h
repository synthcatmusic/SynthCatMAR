#pragma once

#include "../TruePeakMeter/LimiterPeakDetector.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace synthcat::dsp
{
    // Bounded streaming equivalent of OutputPeakGuardResearch, experimental.
    // The finite FIR grid is the target, not continuous ideal reconstruction.
    // No heap allocation, waits, locks or transcendentals in process/reset.
    template<bool Sparse>
    class StreamingOutputPeakGuardImpl final
    {
    public:
        using Sample=std::array<float,2>;
        static constexpr unsigned tail=LimiterPeakDetector::flushSamples;
        static constexpr unsigned maxDelay=2*1024+tail;
        static constexpr unsigned activeSlots=8;
        static constexpr unsigned capSlots=16;
        struct Frame { Sample audio{}; double gain=1.; bool valid=false; };

        bool prepare(unsigned channels,unsigned block,double ceiling,double marginDb) noexcept
        {
            if(channels<1||channels>2||(block!=128&&block!=256&&block!=512&&block!=1024)||
               !std::isfinite(ceiling)||ceiling<.01||ceiling>1.||
               !std::isfinite(marginDb)||marginDb<0.||marginDb>3.)return false;
            channels_=channels;block_=block;latency_=2*block+tail;
            marginFactor_=std::pow(10.,-marginDb/20.);
            target_=ceiling*marginFactor_;
            safe_=target_*(1.-1.e-5);
            for(auto& slot:slots)
                for(unsigned ch=0;ch<channels_;++ch)
                {
                    slot.first[ch].prepare(3.);
                    slot.second[ch].prepare(8.);
                }
            prepared_=true;
            reset();
            return true;
        }

        void reset() noexcept
        {
            for(auto& slot:slots)slot.active=false;
            caps.fill(1.);
            for(auto& v:audioDelay)v={};
            safeDelay.fill(safe_);
            time_=0;pos_=0;targetPos=0;
        }
        unsigned latencySamples()const noexcept{return prepared_?latency_:0;}
        double target()const noexcept{return prepared_?target_:0.;}

        // The optional linear ceiling belongs to this input frame. The
        // causal reconstruction at t represents t-detectorDelay. Each
        // component cap uses the minimum safe target across its entire
        // support and maximum absolute contribution budget across that
        // support, preserving the triangle-inequality bound.
        Frame process(float left,float right=0.f,double frameCeiling=0.) noexcept
        {
            if(!prepared_)return {};
            const Sample x{clean(left),channels_==2?clean(right):0.f};
            const auto t=time_;
            safeDelay[targetPos]=std::isfinite(frameCeiling)&&frameCeiling>=.06&&frameCeiling<=1.
                ?frameCeiling*marginFactor_*(1.-1.e-5):safe_;
            if(++targetPos==safeDelay.size())targetPos=0;
            const double gridSafe=safeDelay[targetPos];
            if(t==0)start(0);
            if(t%block_==0)start(t/block_+1);

            double budget[2][8]{};
            for(auto& slot:slots)
            {
                if(!slot.active)continue;
                const auto distance=t>=slot.center?t-slot.center:slot.center-t;
                const double w=distance>=block_?0.:1.-static_cast<double>(distance)/block_;
                for(unsigned ch=0;ch<channels_;++ch)
                {
                    const auto a=slot.first[ch].process(static_cast<double>(x[ch])*w);
                    for(unsigned k=0;k<2;++k)
                    {
                        const auto y=slot.second[ch].process(a[k]);
                        for(unsigned p=0;p<4;++p)budget[ch][k*4+p]+=std::abs(y[p]);
                    }
                }
            }
            double peak=0.;
            for(unsigned ch=0;ch<channels_;++ch)
                for(double v:budget[ch])peak=std::max(peak,v);

            for(auto& slot:slots)
            {
                if(!slot.active)continue;
                slot.peak=std::max(slot.peak,peak);
                slot.minSafe=std::min(slot.minSafe,gridSafe);
                if(t+1==slot.end)
                {
                    caps[slot.id%capSlots]=slot.peak>slot.minSafe?slot.minSafe/slot.peak:1.;
                    slot.active=false;
                }
            }

            audioDelay[pos_]=x;
            if(++pos_==latency_+1)pos_=0;
            ++time_;
            if(t<latency_)return {};
            const auto n=t-latency_;
            const auto b=n/block_;
            const double w=static_cast<double>(n%block_)/block_;
            const double a=caps[b%capSlots],z=caps[(b+1)%capSlots];
            const double gain=w==0.?a:(1.-w)*a+w*z;
            Frame out;
            out.valid=true;out.gain=gain;
            for(unsigned ch=0;ch<channels_;++ch)
                out.audio[ch]=static_cast<float>(static_cast<double>(audioDelay[pos_][ch])*gain);
            return out;
        }

    private:
        struct Slot
        {
            std::array<peakdetail::InterpolationStage<2,256,Sparse>,2> first;
            std::array<peakdetail::InterpolationStage<4,16,Sparse>,2> second;
            std::uint64_t id=0,center=0,end=0;
            double peak=0.,minSafe=1.;
            bool active=false;
        };
        static float clean(float x) noexcept{return std::isfinite(x)?x:0.f;}
        void start(std::uint64_t b) noexcept
        {
            auto& s=slots[b%activeSlots];
            s.id=b;s.center=b*block_;s.end=s.center+block_+tail;s.peak=0.;s.minSafe=1.;s.active=true;
            for(unsigned ch=0;ch<channels_;++ch)
            {
                s.first[ch].reset();s.second[ch].reset();
            }
        }
        std::array<Slot,activeSlots> slots{};
        std::array<double,capSlots> caps{};
        std::array<Sample,maxDelay+1> audioDelay{};
        std::uint64_t time_=0;
        unsigned channels_=0,block_=0,latency_=0,pos_=0;
        double target_=0.,safe_=0.,marginFactor_=1.;
        std::array<double,LimiterPeakDetector::delaySamples+1> safeDelay{};
        unsigned targetPos=0;
        bool prepared_=false;
    };

    // Dense specialization retained as a same-binary performance/reference control.
    using StreamingOutputPeakGuard=StreamingOutputPeakGuardImpl<true>;
}
