#pragma once
#include "SaturationControls.h"
#include "SaturationCompensation.h"

namespace synthcat::dsp
{
    // Covariance of [dry, Tube, Tape, Transformer, Clean] for a 0.5 peak
    // reference sine. The latter four are normalized by drive. Build once
    // outside processing, then evaluate a bounded quadratic form per chunk.
    class SaturationReferenceTable final
    {
        static constexpr unsigned nodes = 241, points = 1024, dimensions = 5;
        using Vector = std::array<double, dimensions>;
        using Matrix = std::array<Vector, dimensions>;
        std::array<Matrix, nodes> cov {};
    public:
        SaturationReferenceTable() noexcept
        {
            std::array<double, points> input {};
            for (unsigned i=0;i<points;++i)
                input[i]=.5*std::sin (2*saturationPi*i/points);
            for (unsigned d=0;d<nodes;++d)
            {
                const double drive=std::pow (10., d*.1/20.);
                Vector mean {};
                Matrix cross {};
                for (unsigned i=0;i<points;++i)
                {
                    Vector v {}; v[0]=input[i];
                    for (unsigned m=0;m<4;++m)
                        v[m+1]=saturate (input[i]*drive,static_cast<SaturationModel>(m))/drive;
                    Vector delta {};
                    for (unsigned j=0;j<dimensions;++j)
                    {
                        delta[j]=v[j]-mean[j];
                        mean[j]+=delta[j]/(i+1u);
                    }
                    for (unsigned j=0;j<dimensions;++j)
                        for (unsigned k=0;k<dimensions;++k)
                            cross[j][k]+=delta[j]*(v[k]-mean[k]);
                }
                for (unsigned j=0;j<dimensions;++j)
                    for (unsigned k=0;k<dimensions;++k)
                        cov[d][j][k]=cross[j][k]/points;
            }
        }
        double gain (SaturationTargets p, SaturationModel model) const noexcept
        {
            const auto m=static_cast<unsigned>(model);
            if(m>=4) return 1.;
            const auto clamp=[](double x,double lo,double hi,double fallback)
            { return std::isfinite(x)?std::clamp(x,lo,hi):fallback; };
            const double intensity=clamp(p.intensity,0,1,1);
            if(intensity==0) return 1.;
            const double character=clamp(p.character,-1,1,0);
            const double d=clamp(p.driveDb,0,24,0)*10.;
            const auto lo=static_cast<unsigned>(d);
            const auto hi=std::min(lo+1,nodes-1);
            const double frac=d-lo;
            Vector w {};w[0]=1-intensity;
            w[m+1]=intensity*(1-std::abs(character));
            w[(m+(character<0?3u:1u))%4u+1]=intensity*std::abs(character);
            double var=0;
            for(unsigned j=0;j<dimensions;++j)
                for(unsigned k=0;k<dimensions;++k)
                    var+=w[j]*w[k]*((1-frac)*cov[lo][j][k]+frac*cov[hi][j][k]);
            if(!std::isfinite(var)||var<1e-16) return 1.;
            return std::clamp(std::sqrt(.125/var),minCompensationGain,maxCompensationGain);
        }
    };

    // Call only during module/editor construction (not process or reset).
    inline const SaturationReferenceTable& saturationReferenceTable() noexcept
    {
        static const SaturationReferenceTable table;
        return table;
    }
}
