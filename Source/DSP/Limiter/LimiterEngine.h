#pragma once

#include "../TruePeakMeter/LimiterPeakDetector.h"
#include "LookaheadGainScheduler.h"
#include "VariableLookaheadScheduler.h"
#include <memory>
#include <new>
#include <utility>
#include "LimiterGainEnvelope.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dsp
{
    // Experimental standalone input-peak-controlled limiter. The scalar
    // sample ceiling is enforced; reconstructed output TP is NOT guaranteed.
    // Timing is fixed during a stream. Per-input-frame ceiling and live
    // recovery preserve the detector/scheduler/sample alignment.
    class LimiterEngine final
    {
    public:
        static constexpr unsigned detectorDelay=LimiterPeakDetector::delaySamples;
        static constexpr unsigned maxLatency=detectorDelay+LookaheadGainScheduler::maxLookahead;
        struct Config
        {
            double sampleRate=48000.;
            unsigned channels=2;
            unsigned lookahead=240;
            double ceilingDb=-1.;
            double releaseMs=150.;
            double stereoLink=1.;
            bool variableLookahead=false; // reserve 20 ms, interpolate fixed lanes
        };
        struct Frame
        {
            std::array<float,2> audio{};
            std::array<double,2> gain{1.,1.};
            std::array<double,2> reduction{};
            bool valid=false;
            float ceiling=0.f; // request associated with this emitted input frame
        };

        bool prepare(Config c) noexcept
        {
            if(c.channels<1||c.channels>2||c.lookahead>LookaheadGainScheduler::maxLookahead
               ||!std::isfinite(c.ceilingDb)||c.ceilingDb< -24.||c.ceilingDb>0.
               ||!std::isfinite(c.sampleRate)||c.sampleRate<44100.||c.sampleRate>192000.
               ||!std::isfinite(c.releaseMs)||c.releaseMs<5.||c.releaseMs>2000.
               ||!std::isfinite(c.stereoLink)||c.stereoLink<0.||c.stereoLink>1.)
                return false;
            // Allocate only during quiescent prepare, and preserve the
            // previous stream if allocation/configuration fails.
            std::array<std::unique_ptr<VariableLookaheadScheduler>,2> nextBank;
            if(c.variableLookahead)
                for(unsigned ch=0;ch<c.channels;++ch)
                {
                    nextBank[ch].reset(new(std::nothrow) VariableLookaheadScheduler);
                    if(!nextBank[ch]||!nextBank[ch]->prepare(c.sampleRate))return false;
                }
            const double target=std::pow(10.,c.ceilingDb/20.);
            ceiling=static_cast<float>(target);
            if(static_cast<double>(ceiling)>target)
                ceiling=std::nextafter(ceiling,0.f);
            channels=c.channels;
            banks=std::move(nextBank);
            latency=detectorDelay+(banks[0]?banks[0]->lookaheadSamples():c.lookahead);
            for(unsigned ch=0;ch<channels;++ch)
            {
                detectors[ch].prepare();
                if(!banks[ch])schedulers[ch].prepare(c.lookahead);
            }
            envelope.prepare(c.sampleRate,c.releaseMs,c.stereoLink);
            prepared=true;
            reset();
            return true;
        }

        void reset() noexcept
        {
            for(unsigned ch=0;ch<channels;++ch)
            {
                detectors[ch].reset();
                if(banks[ch])banks[ch]->reset();
                else schedulers[ch].reset();
            }
            envelope.reset();
            for(auto& slot:delay)slot={};
            ceilings.fill(ceiling);
            pos=0;seen=0;
        }

        unsigned latencySamples()const noexcept{return prepared?latency:0;}
        float sampleCeiling()const noexcept{return prepared?ceiling:0.f;}

        bool setRecovery(double releaseMs,double stereoLink) noexcept
        {return prepared&&envelope.setRecovery(releaseMs,stereoLink);}

        // Zero sentinel means the original fixed prepared ceiling. The host
        // supplies a positive, rounded-down linear gain for each input frame.
        Frame process(float left,float right=0.f,float frameCeiling=0.f,double lookaheadMs=5.) noexcept
        {
            if(!prepared)return {};
            const std::array<float,2> input{clean(left),channels==2?clean(right):0.f};
            delay[pos]=input;
            ceilings[pos]=std::isfinite(frameCeiling)&&frameCeiling>=.06f&&frameCeiling<=1.f
                ?frameCeiling:ceiling;
            if(++pos==latency+1)pos=0;
            const auto delayed=delay[pos];
            const float delayedCeiling=ceilings[pos];
            const float detectorCeiling=ceilings[(pos+latency-detectorDelay)%(latency+1)];

            std::array<double,2> cap{1.,1.};
            for(unsigned ch=0;ch<channels;++ch)
            {
                const auto p=detectors[ch].process(input[ch]);
                const double requested=p.truePeak>detectorCeiling?static_cast<double>(detectorCeiling)/p.truePeak:1.;
                cap[ch]=banks[ch]?banks[ch]->process(requested,lookaheadMs).gain
                                 :schedulers[ch].process(requested).gain;
            }
            if(channels==1)cap[1]=cap[0];

            // Detector frame at time t belongs to t-D; scheduler output
            // belongs to t-D-L. Startup frames still fill the detector and
            // scheduler, but do not modify envelope state before valid audio.
            if(seen<latency){++seen;return {};}
            const auto g=envelope.process(cap[0],cap[1]);
            Frame out;
            out.valid=true;
            out.ceiling=delayedCeiling;
            out.gain=g.gain;
            out.reduction=g.reduction;
            for(unsigned ch=0;ch<channels;++ch)
            {
                // In exact arithmetic detector phase zero and aligned caps
                // imply |sample * gain| <= ceiling. Clamp is a final
                // floating-point representability guard only, not a TP stage.
                const double y=static_cast<double>(delayed[ch])*g.gain[ch];
                out.audio[ch]=static_cast<float>(std::clamp(y,-static_cast<double>(delayedCeiling),
                                                            static_cast<double>(delayedCeiling)));
            }
            return out;
        }
    private:
        static float clean(float x) noexcept{return std::isfinite(x)?x:0.f;}
        std::array<LimiterPeakDetector,2> detectors;
        std::array<LookaheadGainScheduler,2> schedulers;
        std::array<std::unique_ptr<VariableLookaheadScheduler>,2> banks;
        LimiterGainEnvelope envelope;
        std::array<std::array<float,2>,maxLatency+1> delay{};
        std::array<float,maxLatency+1> ceilings{};
        unsigned channels=0,latency=0,pos=0,seen=0;
        float ceiling=0.f;
        bool prepared=false;
    };
}
