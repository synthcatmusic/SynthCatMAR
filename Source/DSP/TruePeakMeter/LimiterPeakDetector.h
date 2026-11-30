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

        // Keep coefficient generation and dot arithmetic identical for dense
        // and sparse specializations, including compiler FP contraction choices.
#if defined(_MSC_VER)
#define SYNTHCAT_PEAK_SHARED __declspec(noinline)
#elif defined(__GNUC__) && !defined(__clang__) && __GNUC__ >= 9
#define SYNTHCAT_PEAK_SHARED __attribute__((noipa))
#elif defined(__GNUC__) || defined(__clang__)
#define SYNTHCAT_PEAK_SHARED __attribute__((noinline))
#else
#define SYNTHCAT_PEAK_SHARED
#endif
        template<unsigned Factor,unsigned Half>
        struct InterpolationKernel
        {
            using Coefficients=std::array<std::array<double,2*Half>,Factor-1>;
            static SYNTHCAT_PEAK_SHARED void prepare(Coefficients& coeff,double beta) noexcept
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
            }
            static SYNTHCAT_PEAK_SHARED double dot(const double* c,const double* w,
                                                   unsigned begin,unsigned end) noexcept
            {
                double a=0,b=0,d=0,e=0;
                static_assert((2*Half)%4==0,"four-way accumulation");
                for(unsigned i=begin;i<end;i+=4)
                {
                    a+=c[i]*w[i];b+=c[i+1]*w[i+1];
                    d+=c[i+2]*w[i+2];e+=c[i+3]*w[i+3];
                }
                return (a+b)+(d+e);
            }
        };
#undef SYNTHCAT_PEAK_SHARED

        // Integer phase is an exact delayed input. Fractional phases use
        // 2*Half taps and DC-normalized Kaiser-windowed sinc. Mirrored history
        // gives a contiguous window without modulo operations per MAC.
        template<unsigned Factor,unsigned Half,bool Sparse=false>
        class InterpolationStage final
        {
            static constexpr unsigned taps=2*Half+1;
            std::array<double,2*taps> history{};
            std::array<std::array<double,2*Half>,Factor-1> coeff{};
            unsigned pos=0;
            // Conservative nonzero bounding interval, in samples of age.
            // span counts from newest to oldest potentially nonzero sample;
            // newestAge tracks the actual most recent nonzero input.
            unsigned span=0,newestAge=taps;
        public:
            void prepare(double beta) noexcept
            {
                InterpolationKernel<Factor,Half>::prepare(coeff,beta);
                reset();
            }
            void reset() noexcept {history.fill(0.);pos=0;span=0;newestAge=taps;}
            const auto& coefficientsForAudit() const noexcept {return coeff;}
            std::array<double,Factor> process(double x) noexcept
            {
                if constexpr(Sparse)
                {
                    if(span!=0&&span<taps)++span;
                    if(x!=0.)
                    {
                        if(span==0)span=1;
                        newestAge=0;
                    }
                    else if(newestAge<taps)
                    {
                        ++newestAge;
                        if(newestAge==taps)span=0;
                    }
                }
                history[pos]=history[pos+taps]=x;
                if(++pos==taps)pos=0;
                const double* w=history.data()+pos;
                std::array<double,Factor> y{};y[0]=w[Half];++w;
                unsigned begin=0,end=2*Half;
                if constexpr(Sparse)
                {
                    // Fractional pointer skips the oldest history entry.
                    // Round outward to the original four accumulator lanes.
                    // Every omitted coefficient multiplies an exact zero.
                    if(span==0||newestAge>=2*Half)return y;
                    const unsigned first=span>=2*Half?0:2*Half-span;
                    const unsigned last=2*Half-newestAge;
                    begin=first&~3u;
                    end=(last+3u)&~3u;
                }
                for(unsigned phase=1;phase<Factor;++phase)
                {
                    const auto& c=coeff[phase-1];
                    y[phase]=InterpolationKernel<Factor,Half>::dot(c.data(),w,begin,end);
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
