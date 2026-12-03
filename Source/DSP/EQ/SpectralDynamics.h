#pragma once
#include "SpectralWola.h"
#include <limits>

namespace synthcat::eq {
// 8.8b research prototype. One audio owner; prepare only while stopped.
// Local log-magnitude contrast, not a classifier of unwanted resonances.
struct SpectralDynamicsSettings {
    double lowHz=200.,highHz=8000.,prominenceDb=6.,ratio=4.,maxCutDb=12.;
    double gateDb=-90.,attackMs=20.,releaseMs=120.,link=1.;
    unsigned radius=12,guard=2,smooth=2;
};
class SpectralDynamics {
    using Complex=std::complex<double>;
    static constexpr double pi=3.1415926535897932384626433832795;
    unsigned n=0,h=0,width=0,bins=0;
    double rate=0.,scale=0.,attack=0.,release=0.;
    SpectralDynamicsSettings cfg;
    std::vector<double> mask;
    std::array<std::vector<double>,2> levels,prefix,target,state;
    static bool in(double x,double lo,double hi) noexcept {return std::isfinite(x)&&x>=lo&&x<=hi;}
    static double safe(double x) noexcept {return std::isfinite(x)&&std::abs(x)<=1e105?x:0.;}
    double level(Complex z,unsigned k) const noexcept {
        double a=std::hypot(safe(z.real()),safe(z.imag()))*scale*(k==0||k+1==bins?.5:1.);
        return 20.*std::log10(std::max(a,1e-12));
    }
public:
    bool prepare(double fs,unsigned fft,unsigned overlap,unsigned channels,const SpectralDynamicsSettings& s={}) {
        if(!in(fs,8000.,384000.)||!(fft==1024||fft==2048||fft==4096||fft==8192)||
           !(overlap==2||overlap==4||overlap==8)||!(channels==1||channels==2)||
           !in(s.lowHz,0.,fs*.5)||!in(s.highHz,s.lowHz,fs*.5)||
           !in(s.prominenceDb,0.,60.)||!in(s.ratio,1.,40.)||!in(s.maxCutDb,0.,30.)||
           !in(s.gateDb,-120.,0.)||!in(s.attackMs,.01,1000.)||!in(s.releaseMs,1.,5000.)||
           !in(s.link,0.,1.)||s.radius<2||s.radius>64||s.guard>=s.radius||s.smooth>8)return false;
        SpectralDynamics next;next.n=fft;next.h=fft/overlap;next.width=channels;next.bins=fft/2+1;next.rate=fs;next.cfg=s;
        double sum=0.;for(unsigned i=0;i<fft;++i)sum+=std::sin(pi*i/fft);
        next.scale=2./sum;next.attack=-std::expm1(-1000.*next.h/(fs*s.attackMs));next.release=-std::expm1(-1000.*next.h/(fs*s.releaseMs));
        next.mask.resize(next.bins);
        for(unsigned k=0;k<next.bins;++k){const double f=k*fs/fft;next.mask[k]=(f>=s.lowHz&&f<=s.highHz)?1.:0.;}
        for(unsigned c=0;c<channels;++c){next.levels[c].resize(next.bins);next.prefix[c].resize(next.bins+1);next.target[c].resize(next.bins);next.state[c].resize(next.bins);}
        *this=std::move(next);return true;
    }
    void reset() noexcept {for(auto& s:state)std::fill(s.begin(),s.end(),0.);}
    // Positive attenuation in dB; only read from the audio owner (no UI synchronization).
    double attenuation(unsigned c,unsigned k) const noexcept {return c<width&&k<bins?state[c][k]:0.;}
    void operator()(SpectralFrame f) noexcept {
        if(!n||f.fftSize!=n||f.hop!=h||f.width!=width||f.bins!=bins||f.rate!=rate||!f.channels[0]||(width==2&&(!f.channels[1]||f.channels[0]==f.channels[1])))return;
        if(cfg.maxCutDb==0.||cfg.ratio==1.)return; // exact frame pass-through
        for(unsigned c=0;c<width;++c){auto& l=levels[c];auto& p=prefix[c];auto& t=target[c];p[0]=0.;
            for(unsigned k=0;k<bins;++k){l[k]=level(f.channels[c][k],k);p[k+1]=p[k]+l[k];}
            for(unsigned k=0;k<bins;++k){
                const unsigned a=k>cfg.radius?k-cfg.radius:0,b=k>cfg.guard?k-cfg.guard:0;
                const unsigned d=std::min(bins,k+cfg.guard+1),e=std::min(bins,k+cfg.radius+1);
                const unsigned count=b-a+e-d;
                const double base=count?(p[b]-p[a]+p[e]-p[d])/count:l[k];
                t[k]=mask[k]&&l[k]>=cfg.gateDb?std::clamp((l[k]-base-cfg.prominenceDb)*(1.-1./cfg.ratio),0.,cfg.maxCutDb):0.;
            }
        }
        if(width==2&&cfg.link>0.)for(unsigned k=0;k<bins;++k){const double m=std::max(target[0][k],target[1][k]);for(unsigned c=0;c<2;++c)target[c][k]=cfg.link==1.?m:target[c][k]+(m-target[c][k])*cfg.link;}
        // Triangular smoothing of attenuation, only within selected region. Mask after smoothing
        // to guarantee untouched bins outside the selected interval. No phase rotation.
        for(unsigned c=0;c<width;++c)for(unsigned k=0;k<bins;++k){
            if(!mask[k])continue;
            double sum=0.,weight=0.;const unsigned lo=k>cfg.smooth?k-cfg.smooth:0,hi=std::min(bins-1,k+cfg.smooth);
            for(unsigned j=lo;j<=hi;++j)if(mask[j]){const double w=cfg.smooth+1.-std::abs(double(j)-k);sum+=w*target[c][j];weight+=w;}
            const double goal=std::clamp(sum/weight,0.,cfg.maxCutDb);
            auto& a=state[c][k];a+=(goal-a)*(goal>a?attack:release);if(a<1e-12)a=0.;
            if(a>0.)f.channels[c][k]*=std::pow(10.,-a/20.);
        }
    }
};
}
