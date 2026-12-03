#include "Source/DSP/EQ/SpectralMultiDynamics.h"
#include "Source/DSP/EQ/StagedSpectralEngine.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat::eq;
int main(){unsigned long long checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 const auto near=[](double a,double b,double tol=1e-12){return std::abs(a-b)<=tol;};
 for(double hz:{10.,100.,1000.,10000.,30000.})for(double q:{.1,.707,1.,4.,30.}){
    SpectralBandEnvelope bell{SpectralEnvelopeShape::bell,hz,q},low{SpectralEnvelopeShape::lowShelf,hz,q},high{SpectralEnvelopeShape::highShelf,hz,q};
    ck(bell.valid()&&low.valid()&&high.valid());ck(near(bell.weight(hz),1));ck(near(low.weight(hz),.5));ck(near(high.weight(hz),.5));ck(near(bell.weight(hz*std::pow(2.,.5/q)),.5));ck(near(high.weight(hz*std::pow(2.,.5/q)),.9));
    ck(bell.weight(0)==0&&low.weight(0)==1&&high.weight(0)==0);
    for(int k=-100;k<=100;++k){const double o=k/20.,f=hz*std::pow(2.,o),p=std::pow(2.,-4.*q*q*o*o),s=1./(1.+std::pow(81.,-q*o));ck(near(bell.weight(f),p));ck(near(high.weight(f),s));ck(near(low.weight(f),1.-s));ck(near(high.weight(f)+low.weight(f),1.));}
 }
 SpectralBandEnvelope invalid{SpectralEnvelopeShape::bell,0.,1.};ck(!invalid.valid());ck(invalid.weight(100)==0.);ck(SpectralBandEnvelope{}.weight(std::numeric_limits<double>::quiet_NaN())==0.);
 // Same calibrated detector, independent expected depth ratio. Use broad hard-region
 // baseline, then each parametric envelope, both reference and optimized engines.
 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned n:{1024u,2048u,4096u,8192u})for(unsigned overlap:{2u,4u,8u})for(unsigned ch:{1u,2u}){
    SpectralBandConfiguration cfg{};auto& b=cfg[0];b.enabled=true;b.dynamics.lowHz=0.;b.dynamics.highHz=fs*.5;b.dynamics.attackMs=.01;b.dynamics.releaseMs=1.;b.dynamics.smooth=2;b.dynamics.prominenceDb=0.;b.dynamics.gateDb=-120.;
    SpectralMultiDynamics reference;ck(reference.prepare(fs,n,overlap,ch,cfg));const unsigned bins=n/2+1;
    std::vector<std::complex<double>> l(bins),r(bins),a(bins),c(bins),d(bins),e(bins);
    for(unsigned k=0;k<bins;++k){l[k]={k%11==0?100.:1.,0.};r[k]={k%13==0?80.:1.,0.};}
    auto frame=[&](auto& x,auto& y){return SpectralFrame{{x.data(),ch==2?y.data():nullptr},bins,ch,n,n/overlap,fs,0};};
    a=l;c=r;reference.process(frame(a,c));
    for(auto shape:{SpectralEnvelopeShape::bell,SpectralEnvelopeShape::lowShelf,SpectralEnvelopeShape::highShelf}){
       cfg[0].envelope={shape,2000.,2.};SpectralMultiDynamics direct;OptimizedSpectralMultiDynamics opt;ck(direct.prepare(fs,n,overlap,ch,cfg));ck(opt.prepare(fs,n,overlap,ch,cfg));a=l;c=r;d=l;e=r;direct.process(frame(a,c));opt.process(frame(d,e));
       for(unsigned k=0;k<bins;++k)for(unsigned j=0;j<ch;++j){const double expected=reference.attenuation(j,k)*cfg[0].envelope.weight(k*fs/n);ck(near(direct.attenuation(j,k),expected));ck(near(opt.attenuation(j,k),expected));ck(near(direct.attenuation(j,k),opt.attenuation(j,k)));}
       ck(a==d&&c==e);direct.reset();ck(direct.peak(0)==0.);
    }
    // Distinct masks must never be deduplicated as the same detector trajectory.
    cfg[1]=cfg[0];cfg[1].envelope.shape=SpectralEnvelopeShape::lowShelf;OptimizedSpectralMultiDynamics opt;ck(opt.prepare(fs,n,overlap,ch,cfg));a=l;c=r;opt.process(frame(a,c));
    for(unsigned k=0;k<bins;++k)for(unsigned j=0;j<ch;++j){const double ref=reference.attenuation(j,k);ck(near(opt.bandAttenuation(0,j,k),ref*cfg[0].envelope.weight(k*fs/n)));ck(near(opt.bandAttenuation(1,j,k),ref*cfg[1].envelope.weight(k*fs/n)));ck(near(opt.attenuation(j,k),std::max(opt.bandAttenuation(0,j,k),opt.bandAttenuation(1,j,k))));}
 }
 std::cout<<checks<<" checks passed\n";
}
