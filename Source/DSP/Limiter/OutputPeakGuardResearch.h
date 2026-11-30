#pragma once

#include "../TruePeakMeter/LimiterPeakDetector.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>
#include <utility>

namespace synthcat::dsp
{
    // OFFLINE research prototype. Allocates and analyzes a whole finite record.
    // Never call from processBlock. Bounds the specified finite FIR grid, not
    // ideal continuous reconstruction or the output of a codec/DAC.
    class OutputPeakGuardResearch final
    {
    public:
        using Sample=std::array<float,2>;
        static constexpr unsigned maxSamples=131072;
        struct Result
        {
            std::vector<Sample> audio;
            std::vector<double> gain;
            double target=0.,verifiedPeak=0.;
        };

        // Common gain for stereo preserves instantaneous channel balance.
        // On failed validation result is left unchanged.
        static bool process(const std::vector<Sample>& input,unsigned channels,
                            unsigned block,double ceiling,double marginDb,Result& result)
        {
            if(channels<1||channels>2||input.size()>maxSamples||
               (block!=128&&block!=256&&block!=512&&block!=1024)||
               !std::isfinite(ceiling)||ceiling<=0.||ceiling>1.||
               !std::isfinite(marginDb)||marginDb<0.||marginDb>3.)return false;
            for(const auto& x:input)for(unsigned ch=0;ch<channels;++ch)
                if(!std::isfinite(x[ch]))return false;
            Result out;
            out.target=ceiling*std::pow(10.,-marginDb/20.);
            if(input.empty()){result=std::move(out);return true;}

            const auto n=static_cast<unsigned>(input.size());
            const unsigned last=(n-1+block-1)/block;
            constexpr unsigned tail=LimiterPeakDetector::flushSamples;
            // Each channel and each grid point has its own absolute
            // contribution budget. Do not combine channel amplitudes.
            std::vector<std::array<double,2>> budget(static_cast<std::size_t>(n+tail)*8);
            std::vector<double> caps(last+1,1.);
            peakdetail::InterpolationStage<2,256> first;
            peakdetail::InterpolationStage<4,16> second;
            first.prepare(3.);second.prepare(8.);
            for(unsigned b=0;b<=last;++b)
            {
                const unsigned center=b*block;
                const unsigned begin=center>=block?center-block:0;
                const unsigned end=std::min(n,center+block);
                for(unsigned ch=0;ch<channels;++ch)
                {
                    first.reset();second.reset();
                    for(unsigned i=begin;i<end+tail;++i)
                    {
                        const double w=i<end?weight(i,center,block):0.;
                        const double x=i<end?static_cast<double>(input[i][ch])*w:0.;
                        const auto a=first.process(x);
                        for(unsigned k=0;k<2;++k)
                        {
                            const auto y=second.process(a[k]);
                            for(unsigned p=0;p<4;++p)
                                budget[static_cast<std::size_t>(i)*8+k*4+p][ch]+=std::abs(y[p]);
                        }
                    }
                }
            }

            // Small arithmetic headroom, separate from optional acoustic
            // diagnostic margin. Final verification on float output is mandatory.
            const double safe=out.target*(1.-1.e-5);
            for(unsigned b=0;b<=last;++b)
            {
                const unsigned center=b*block;
                const unsigned begin=center>=block?center-block:0;
                const unsigned end=std::min(n,center+block);
                double peak=0.;
                for(std::size_t i=static_cast<std::size_t>(begin)*8;
                    i<static_cast<std::size_t>(end+tail)*8;++i)
                    for(unsigned ch=0;ch<channels;++ch)peak=std::max(peak,budget[i][ch]);
                caps[b]=peak>safe?safe/peak:1.;
            }

            out.audio.resize(n);out.gain.resize(n);
            for(unsigned i=0;i<n;++i)
            {
                const unsigned b=i/block;
                const double w=static_cast<double>(i%block)/block;
                const double g=w==0.?caps[b]:(1.-w)*caps[b]+w*caps[b+1];
                out.gain[i]=g;
                for(unsigned ch=0;ch<channels;++ch)
                    out.audio[i][ch]=static_cast<float>(static_cast<double>(input[i][ch])*g);
            }

            // Independently stream actual rounded output through the existing
            // detector including its complete finite tail. Reject any excess.
            LimiterPeakDetector verify;
            for(unsigned ch=0;ch<channels;++ch)
            {
                verify.prepare();
                for(unsigned i=0;i<n+tail;++i)
                    out.verifiedPeak=std::max(out.verifiedPeak,
                        verify.process(i<n?out.audio[i][ch]:0.f).truePeak);
            }
            if(!std::isfinite(out.verifiedPeak)||out.verifiedPeak>out.target)return false;
            result=std::move(out);
            return true;
        }

    private:
        static double weight(unsigned i,unsigned center,unsigned block) noexcept
        {
            const unsigned distance=i>=center?i-center:center-i;
            return distance>=block?0.:1.-static_cast<double>(distance)/block;
        }
    };
}
