#pragma once
#include "../../DSP/EQ/StaticBiquad.h"
#include <cstddef>
namespace synthcat::gui::fineq {
// Additive minimum-phase stereo Bell correction, sampled on the full log axis.
// This is an off-audio-thread bounded greedy fit, not a global optimum.
struct SketchFit {
    static constexpr std::size_t points=161,capacity=8;
    using Curve=std::array<double,points>;
    struct Band {double hz=1000.,gain=0.,q=1.;};
    std::array<Band,capacity> bands{};
    Curve response{};
    std::size_t count=0;
    double rms=0.,maximum=0.;bool valid=false;
};
inline double sketchFrequency(double rate,double x) noexcept {
    return 10.*std::exp(std::clamp(x,0.,1.)*std::log(std::min(rate*.499,30000.)/10.));
}
inline bool sketchBell(double rate,const SketchFit::Band& band,SketchFit::Curve& curve) noexcept {
    eq::Coeff c;if(!eq::design(rate,{eq::Shape::bell,band.hz,band.gain,band.q},c))return false;
    for(std::size_t i=0;i<curve.size();++i){
        curve[i]=20.*std::log10(std::max(1.e-12,std::abs(eq::response(c,rate,sketchFrequency(rate,double(i)/(curve.size()-1))))));
        if(!std::isfinite(curve[i]))return false;
    }
    return true;
}
inline double sketchError(const SketchFit::Curve& target,const SketchFit::Curve& response) noexcept {
    double sum=0.;for(std::size_t i=0;i<target.size();++i){const double d=target[i]-response[i];sum+=d*d;}return sum;
}
inline SketchFit fitSketch(const SketchFit::Curve& target,double rate,std::size_t budget=SketchFit::capacity,double tolerance=.35,double peakTolerance=1.) noexcept {
    SketchFit fit;
    if(!std::isfinite(rate)||rate<8000.||rate>384000.||budget>fit.capacity||!std::isfinite(tolerance)||tolerance<0.||!std::isfinite(peakTolerance)||peakTolerance<0.)return fit;
    for(double d:target)if(!std::isfinite(d)||std::abs(d)>30.)return fit;
    double error=sketchError(target,fit.response);
    using Band=SketchFit::Band;using Curve=SketchFit::Curve;
    const auto candidate=[&](Band b,const Curve& base,double& best,Band& chosen,Curve& chosenResponse){
        b.hz=std::clamp(b.hz,10.,std::min(rate*.49,30000.));b.q=std::clamp(b.q,.1,30.);
        b.gain=std::round(std::clamp(b.gain,-30.,30.)*10.)/10.;
        Curve trial;if(!sketchBell(rate,b,trial))return;
        for(std::size_t i=0;i<trial.size();++i)trial[i]+=base[i];
        const double cost=sketchError(target,trial);
        if(cost+1.e-10<best){best=cost;chosen=b;chosenResponse=trial;}
    };
    for(std::size_t step=0;step<budget;++step){
        std::size_t peak=0;for(std::size_t i=1;i<fit.points;++i)if(std::abs(target[i]-fit.response[i])>std::abs(target[peak]-fit.response[peak]))peak=i;
        const double residual=target[peak]-fit.response[peak];
        if(std::sqrt(error/fit.points)<=tolerance&&std::abs(residual)<=peakTolerance)break;
        double best=error;Band chosen;Curve chosenResponse{};
        for(int offset:{-2,0,2}){
            const double x=std::clamp(double(peak)+offset,0.,double(fit.points-1))/(fit.points-1);
            for(double q:{.25,.5,.7071067811865476,1.,2.,4.,8.,16.,30.})
                for(double scale:{.5,1.,1.5})candidate({sketchFrequency(rate,x),residual*scale,q},fit.response,best,chosen,chosenResponse);
        }
        if(error-best<1.e-6)break;
        fit.bands[fit.count++]=chosen;fit.response=chosenResponse;error=best;
        // Bounded coordinate refinement. Re-evaluate the exact Bell response
        // for every trial, accepting only monotonic reductions in squared error.
        for(double delta:{.12,.06,.025})for(std::size_t j=0;j<fit.count;++j){
            Curve old,base=fit.response;if(!sketchBell(rate,fit.bands[j],old))return {};
            for(std::size_t i=0;i<base.size();++i)base[i]-=old[i];
            const Band b=fit.bands[j];chosen=b;chosenResponse=fit.response;best=error;
            for(double direction:{-1.,1.}){
                auto trial=b;trial.hz*=std::exp2(direction*delta);candidate(trial,base,best,chosen,chosenResponse);
                trial=b;trial.q*=std::exp2(direction*delta*4.);candidate(trial,base,best,chosen,chosenResponse);
                trial=b;trial.gain+=direction*delta*10.;candidate(trial,base,best,chosen,chosenResponse);
            }
            fit.bands[j]=chosen;fit.response=chosenResponse;error=best;
        }
    }
    fit.rms=std::sqrt(sketchError(target,fit.response)/fit.points);
    for(std::size_t i=0;i<fit.points;++i)fit.maximum=std::max(fit.maximum,std::abs(target[i]-fit.response[i]));
    fit.valid=true;return fit;
}
}
