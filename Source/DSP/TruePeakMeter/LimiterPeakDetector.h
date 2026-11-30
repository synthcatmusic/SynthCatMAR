#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace synthcat::dsp
{
    namespace peakdetail
    {
        inline constexpr double pi = 3.1415926535897932384626433832795;
        inline double i0(double x) noexcept
        {
            double sum=1.,term=1.;
            for(unsigned k=1;k<80;++k)
            {
                term*=x*x/(4.*k*k);sum+=term;
                if(term<1e-18*sum)break;
            }
            return sum;
        }

        // Integer phase is an exact delayed input. Fractional phases use
        // 2*Half taps and DC-normalized Kaiser-windowed sinc. Mirrored history
        // gives a contiguous window without modulo operations per MAC.
        template<unsigned Factor,unsigned Half>
        class InterpolationStage final
        {
            static constexpr unsigned taps=2*Half+1;
            std::array<double,2*taps> history{};
            std::array<std::array<double,2*Half>,Factor-1> coeff{};
            unsigned pos=0;
        public:
            void prepare(double beta) noexcept
            {
                const double norm=i0(beta);
                for(unsigned phase=1;phase<Factor;++phase)
                {
                    auto& c=coeff[phase-1];double sum=0.;
                    for(unsigned i=0;i<2*Half;++i)
                    {
                        const double t=static_cast<double>(Half)-1.-i+static_cast<double>(phase)/Factor;
                        const double r=t/Half;
                        c[i]=std::sin(pi*t)/(pi*t)*i0(beta*std::sqrt(std::max(0.,1.-r*r)))/norm;
                        sum+=c[i];
                    }
                    for(auto& v:c)v/=sum;
                }
                reset();
            }
            void reset() noexcept {history.fill(0.);pos=0;}
            std::array<double,Factor> process(double x) noexcept
            {
                history[pos]=history[pos+taps]=x;
                if(++pos==taps)pos=0;
                const double* w=history.data()+pos;
                std::array<double,Factor> y{};y[0]=w[Half];++w;
                for(unsigned phase=1;phase<Factor;++phase)
                {
                    const auto& c=coeff[phase-1];
                    double a=0,b=0,d=0,e=0;
                    static_assert((2*Half)%4==0,"four-way accumulation");
                    for(unsigned i=0;i<2*Half;i+=4)
                    {
                        a+=c[i]*w[i];b+=c[i+1]*w[i+1];
                        d+=c[i+2]*w[i+2];e+=c[i+3]*w[i+3];
                    }
                    y[phase]=(a+b)+(d+e);
                }
                return y;
            }
        };
    }

    // Phase 6.1 experimental high-resolution detector, NOT an output limiter
    // and not a replacement for the existing BS.1770-style meter yet.
    // Always 8x, including 192 kHz. Fixed 264-input-sample analysis delay.
    // After prepare, process/reset do not allocate, lock or call transcendentals.
    class LimiterPeakDetector final
    {
    public:
        static constexpr unsigned factor=8,delaySamples=264;
        static constexpr unsigned macsPerInput=512+2*3*32;
        // Last nonzero FIR support < 528 base samples. Flush 528 zeros after
        // finite streams to cover all filter ringing (not host audio latency).
        static constexpr unsigned flushSamples=528;
        struct Frame
        {
            std::array<double,factor> phases{};
            double truePeak=0.,delayedSample=0.;
        };
        void prepare() noexcept {first.prepare(3.);second.prepare(8.);prepared=true;}
        void reset() noexcept {first.reset();second.reset();}
        Frame process(float input) noexcept
        {
            if(!prepared)return {};
            const double x=std::isfinite(input)?static_cast<double>(input):0.;
            const auto up=first.process(x);
            Frame frame;
            for(unsigned i=0;i<2;++i)
            {
                const auto y=second.process(up[i]);
                for(unsigned p=0;p<4;++p)
                {
                    const double v=y[p];
                    frame.phases[i*4+p]=v;
                    frame.truePeak=std::max(frame.truePeak,std::abs(v));
                }
            }
            frame.delayedSample=std::abs(frame.phases[0]);
            return frame;
        }
    private:
        peakdetail::InterpolationStage<2,256> first;
        peakdetail::InterpolationStage<4,16> second;
        bool prepared=false;
    };
}
