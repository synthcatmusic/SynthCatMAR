#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dynamics {
// Signed key only, before rectification or magnitude-domain source mixing.
// Independent 12 dB/oct Butterworth HP/LP, two channels, no allocation.
struct SidechainFilterSettings {
    bool highPass=false,lowPass=false;
    double highPassHz=80.,lowPassHz=12000.;
};
class CompressorSidechainFilter {
public:
    void prepare(double rate,SidechainFilterSettings s={}) noexcept {
        fs=std::isfinite(rate)?std::clamp(rate,8000.,384000.):48000.;
        rampLength=static_cast<unsigned>(std::round(fs*.020));
        hpHz=lpHz=-1.;
        configure(s);reset();
    }
    void setTargets(SidechainFilterSettings s) noexcept {configure(s);}
    void reset() noexcept {
        for(auto& c:channels)c={};
        hp.snap();lp.snap();hpMix.snap();lpMix.snap();
        highCoefficients=coefficients(hp.value);lowCoefficients=coefficients(lp.value);
    }
    std::array<double,2> process(double left,double right) noexcept {
        if(hp.remaining)highCoefficients=coefficients(hp.next());
        if(lp.remaining)lowCoefficients=coefficients(lp.next());
        const double hm=hpMix.next(),lm=lpMix.next();
        return {processChannel(left,channels[0],highCoefficients,lowCoefficients,hm,lm),
                processChannel(right,channels[1],highCoefficients,lowCoefficients,hm,lm)};
    }
    static constexpr int latencySamples() noexcept {return 0;}
private:
    struct Ramp {
        double value=0.,target=0.,step=0.;unsigned remaining=0;
        void set(double v,unsigned n) noexcept {
            if(v==target)return;
            target=v;remaining=n;step=(target-value)/double(n);
        }
        void snap() noexcept {value=target;remaining=0;step=0.;}
        double next() noexcept {if(remaining&&--remaining==0)snap();else if(remaining)value+=step;return value;}
    };
    struct Coefficients {double a1,a2,a3;};
    struct State {double i1=0.,i2=0.;};
    struct Channel {State high,low;};
    static constexpr double k=1.4142135623730950488;
    static constexpr double pi=3.14159265358979323846;
    double cutoff(double hz,double fallback) const noexcept {
        return std::clamp(std::isfinite(hz)?hz:fallback,10.,fs*.45);
    }
    void configure(SidechainFilterSettings s) noexcept {
        const auto h=cutoff(s.highPassHz,80.),l=cutoff(s.lowPassHz,12000.);
        if(h!=hpHz){hpHz=h;hp.set(std::tan(pi*h/fs),rampLength);}
        if(l!=lpHz){lpHz=l;lp.set(std::tan(pi*l/fs),rampLength);}
        hpMix.set(s.highPass?1.:0.,rampLength);lpMix.set(s.lowPass?1.:0.,rampLength);
    }
    static Coefficients coefficients(double g) noexcept {
        const double a1=1./(1.+g*(g+k)),a2=g*a1;
        return {a1,a2,g*a2};
    }
    // Topology-preserving state-variable filter, Q=1/sqrt(2).
    static double tick(double x,State& s,Coefficients c,bool high) noexcept {
        const double v3=x-s.i2,v1=c.a1*s.i1+c.a2*v3,v2=s.i2+c.a2*s.i1+c.a3*v3;
        s.i1=2.*v1-s.i1;s.i2=2.*v2-s.i2;
        if(std::abs(s.i1)<1.e-24)s.i1=0.;
        if(std::abs(s.i2)<1.e-24)s.i2=0.;
        return high?x-k*v1-v2:v2;
    }
    static double blend(double dry,double wet,double m) noexcept {
        return m==0.?dry:m==1.?wet:dry+(wet-dry)*m;
    }
    static double processChannel(double x,Channel& s,Coefficients h,Coefficients l,double hm,double lm) noexcept {
        x=std::isfinite(x)?x:0.;
        const double bounded=std::clamp(x,-1.e6,1.e6);
        const double high=tick(bounded,s.high,h,true);
        const double intermediate=blend(bounded,high,hm);
        const double low=tick(intermediate,s.low,l,false);
        // Both disabled: preserve even signed zero and the original finite key.
        if(hm==0.&&lm==0.)return x;
        return blend(intermediate,low,lm);
    }
    double fs=48000.;unsigned rampLength=960;
    Ramp hp,lp,hpMix,lpMix;
    double hpHz=-1.,lpHz=-1.;
    Coefficients highCoefficients=coefficients(0.),lowCoefficients=coefficients(0.);
    std::array<Channel,2> channels{};
};
}
