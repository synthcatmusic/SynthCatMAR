#pragma once
#include "../../DSP/EQ/StaticBiquad.h"
#include <cstddef>

namespace synthcat::gui::fineq {
// Off-audio-thread math only. Each element is INTEGRATED mean-square power
// in a nonoverlapping logarithmic frequency cell, not a display FFT peak.
// Both captures must be projected to this same grid before comparison.
struct MatchProfile {
    static constexpr std::size_t points=161;
    using Curve=std::array<double,points>;
    double rate=0.;Curve power{};
};
inline bool matchRate(double rate) noexcept {return std::isfinite(rate)&&rate>=8000.&&rate<=384000.;}
inline double matchFrequency(double rate,std::size_t i) noexcept {
    return 20.*std::exp(double(i)/(MatchProfile::points-1)*std::log(std::min(20000.,rate*.45)/20.));
}
// Cell edges are geometric midpoints, clipped to the analysis interval.
inline double matchCellEdge(double rate,std::size_t edge) noexcept {
    if(edge==0)return matchFrequency(rate,0);
    if(edge>=MatchProfile::points)return matchFrequency(rate,MatchProfile::points-1);
    return std::sqrt(matchFrequency(rate,edge-1)*matchFrequency(rate,edge));
}
inline bool validMatchProfile(const MatchProfile& p) noexcept {
    if(!matchRate(p.rate))return false;
    for(double x:p.power)if(!std::isfinite(x)||x<0.||x>1.e12)return false;
    return true;
}
struct MatchTarget {
    MatchProfile::Curve db{},weight{};
    double rate=0.,levelOffsetDb=0.;std::size_t reliable=0;bool valid=false;
};
inline double matchMean(const MatchProfile::Curve& x,const MatchProfile::Curve& w) noexcept {
    double sum=0.,weight=0.;for(std::size_t i=0;i<x.size();++i){sum+=x[i]*w[i];weight+=w[i];}
    return weight>0.?sum/weight:0.;
}
// Level-independent tonal target. Relative support gate avoids noise-floor
// division and rejects sparse/narrowband captures. Smoothing never gives an
// untrusted cell a nonzero fit weight. Centering is in dB, not loudness.
inline MatchTarget buildMatchTarget(const MatchProfile& programme,const MatchProfile& reference,double strength=1.,double limit=12.,double smoothOctaves=1./12.) noexcept {
    MatchTarget t;
    if(!validMatchProfile(programme)||!validMatchProfile(reference)||programme.rate!=reference.rate||!std::isfinite(strength)||strength<0.||strength>1.||!std::isfinite(limit)||limit<=0.||limit>30.||!std::isfinite(smoothOctaves)||smoothOctaves<0.||smoothOctaves>1.)return t;
    const auto a=*std::max_element(programme.power.begin(),programme.power.end()),b=*std::max_element(reference.power.begin(),reference.power.end());
    if(a<1.e-12||b<1.e-12)return t;
    MatchProfile::Curve raw{};std::size_t first=raw.size(),last=0;
    for(std::size_t i=0;i<raw.size();++i){const double p=programme.power[i],r=reference.power[i];
        if(p<std::max(1.e-20,a*1.e-6)||r<std::max(1.e-20,b*1.e-6))continue;
        raw[i]=10.*(std::log10(r)-std::log10(p));t.weight[i]=1.;++t.reliable;first=std::min(first,i);last=i;
    }
    if(t.reliable<12||matchFrequency(programme.rate,last)/matchFrequency(programme.rate,first)<4.)return {};
    t.rate=programme.rate;
    t.levelOffsetDb=matchMean(raw,t.weight);
    const double step=std::log2(std::min(20000.,t.rate*.45)/20.)/(raw.size()-1);
    for(std::size_t i=0;i<raw.size();++i)if(t.weight[i]>0.){
        double value=raw[i];
        if(smoothOctaves>0.){double sum=0.,w=0.;for(std::size_t j=0;j<raw.size();++j)if(t.weight[j]>0.){
            const double d=(double(j)-double(i))*step/smoothOctaves;if(std::abs(d)>4.)continue;
            const double k=std::exp(-.5*d*d);sum+=k*raw[j];w+=k;
        }value=sum/w;}
        t.db[i]=value;
    }
    const double mean=matchMean(t.db,t.weight);
    for(std::size_t i=0;i<raw.size();++i)if(t.weight[i]>0.)t.db[i]=std::clamp(strength*(t.db[i]-mean),-limit,limit);
    t.valid=true;return t;
}
struct MatchFit {
    static constexpr std::size_t capacity=8;
    std::array<eq::Settings,capacity> bands{};
    MatchProfile::Curve response{};std::size_t count=0;
    double rms=0.,initialRms=0.;bool valid=false;
};
inline bool matchBandResponse(double rate,const eq::Settings& s,MatchProfile::Curve& out) noexcept {
    eq::Coeff c;if(!eq::design(rate,s,c))return false;
    for(std::size_t i=0;i<out.size();++i){out[i]=20.*std::log10(std::max(1.e-12,std::abs(eq::response(c,rate,matchFrequency(rate,i)))));if(!std::isfinite(out[i]))return false;}
    return true;
}
// Shape-only least squares: remove a constant from target-response residual.
// The separately estimated power compensation is never baked into the bands.
inline double matchCost(const MatchTarget& t,const MatchProfile::Curve& response) noexcept {
    MatchProfile::Curve d{};for(std::size_t i=0;i<d.size();++i)d[i]=t.db[i]-response[i];
    const double mean=matchMean(d,t.weight);double sum=0.;for(std::size_t i=0;i<d.size();++i)sum+=t.weight[i]*(d[i]-mean)*(d[i]-mean);
    return sum;
}
inline MatchFit fitMatch(const MatchTarget& t,std::size_t budget=MatchFit::capacity) noexcept {
    MatchFit f;if(!t.valid||!matchRate(t.rate)||budget>f.capacity)return f;
    double weight=0.;for(std::size_t i=0;i<t.db.size();++i){if(!std::isfinite(t.db[i])||std::abs(t.db[i])>30.||!std::isfinite(t.weight[i])||t.weight[i]<0.||t.weight[i]>1.)return f;weight+=t.weight[i];}
    if(weight<12.)return f;
    double cost=matchCost(t,f.response);f.initialRms=std::sqrt(cost/weight);
    for(std::size_t n=0;n<budget&&cost/weight>.04;++n){
        MatchProfile::Curve residual{};for(std::size_t i=0;i<residual.size();++i)residual[i]=t.db[i]-f.response[i];
        const double mean=matchMean(residual,t.weight);std::size_t peak=0;double amplitude=0.;
        for(std::size_t i=0;i<residual.size();++i)if(t.weight[i]>0.&&std::abs(residual[i]-mean)>std::abs(amplitude)){peak=i;amplitude=residual[i]-mean;}
        double best=cost;eq::Settings chosen;MatchProfile::Curve bestCurve{};
        // Bounded search; also explore shelf corners across the trusted span.
        auto trial=[&](eq::Settings s){MatchProfile::Curve r{};if(!matchBandResponse(t.rate,s,r))return;
            for(std::size_t i=0;i<r.size();++i){r[i]+=f.response[i];if(std::abs(r[i])>18.)return;}
            const double e=matchCost(t,r);if(e+1.e-9<best){best=e;chosen=s;bestCurve=r;}};
        for(int offset:{-4,0,4})for(double q:{.25,.5,1.,2.,4.,8.,16.,30.})for(double scale:{.5,1.,1.5}){
            auto i=std::size_t(std::clamp(int(peak)+offset,0,int(residual.size()-1)));
            trial({eq::Shape::bell,matchFrequency(t.rate,i),std::round(std::clamp(amplitude*scale,-12.,12.)*10.)/10.,q,1.});
        }
        for(std::size_t i=8;i<residual.size();i+=8)if(t.weight[i]>0.)for(auto shape:{eq::Shape::lowShelf,eq::Shape::highShelf})for(double gain:{-12.,-6.,-3.,3.,6.,12.})
            trial({shape,matchFrequency(t.rate,i),gain,1.,1.});
        if(cost-best<1.e-8)break;
        f.bands[f.count++]=chosen;f.response=bestCurve;cost=best;
    }
    f.rms=std::sqrt(cost/weight);f.valid=true;return f;
}
struct MatchGain {double db=0.;bool valid=false,limited=false;};
// Predicted broadband mean-square compensation on the captured programme.
// Cell-centre approximation, no LUFS/true-peak guarantee, no automatic write.
inline MatchGain estimateMatchGain(const MatchProfile& programme,const MatchProfile::Curve& response,double limit=12.) noexcept {
    MatchGain g;if(!validMatchProfile(programme)||!std::isfinite(limit)||limit<=0.||limit>30.)return g;
    double before=0.,after=0.;for(std::size_t i=0;i<response.size();++i){if(!std::isfinite(response[i])||std::abs(response[i])>120.)return g;before+=programme.power[i];after+=programme.power[i]*std::pow(10.,response[i]/10.);}
    if(before<1.e-12||after<=0.||!std::isfinite(after))return g;
    const double db=10.*std::log10(before/after);g.db=std::clamp(db,-limit,limit);g.limited=g.db!=db;g.valid=true;return g;
}
}
