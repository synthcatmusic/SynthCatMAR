#include "Source/DSP/EQ/SpectralMultiDynamics.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::eq;
int main(){
    unsigned long long checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned n:{1024u,8192u})for(unsigned overlap:{2u,8u})for(unsigned ch:{1u,2u}){
        SpectralBandConfiguration cfg{};
        for(unsigned i=0;i<24;++i){auto& b=cfg[i];b.enabled=i!=23;b.source=static_cast<KeySource>((i/6)%3);auto& s=b.dynamics;s.lowHz=0;s.highHz=fs*.5;s.attackMs=1+i;s.releaseMs=20+i;s.link=i/6==1?.35:1.;s.smooth=(i/6)*2;s.gateDb=-120.;s.prominenceDb=1.;b.envelope={static_cast<SpectralEnvelopeShape>(1+i%3),200.+100.*i,.7+.1*i};}
        cfg[3]=cfg[0]; // identical full trajectory
        cfg[4].dynamics.ratio=7.;cfg[5].dynamics.maxCutDb=4.;cfg[11].dynamics.guard=1;
        cfg[18].envelope={};cfg[18].dynamics.lowHz=250;cfg[18].dynamics.highHz=3000;
        cfg[19]=cfg[18];cfg[20].dynamics.maxCutDb=0.;cfg[21].dynamics.ratio=1.;
        SpectralMultiDynamics reference;OptimizedSpectralMultiDynamics optimized;
        ck(reference.prepare(fs,n,overlap,ch,cfg));ck(optimized.prepare(fs,n,overlap,ch,cfg));
        const unsigned bins=n/2+1;using C=std::complex<double>;
        std::vector<C> l(bins),r(bins),a(bins),b(bins),pre(bins),ext(bins);
        for(unsigned f=0;f<8;++f){
            if(f==4){reference.reset();optimized.reset();}
            for(unsigned k=0;k<bins;++k){l[k]={double((k+f)%11==0?100:1),.2};r[k]={double((k+2*f)%13==0?80:2),-.1};pre[k]={double((k+3*f)%17==0?60:1),.1};ext[k]={double((k+5*f)%19==0?120:3),.4};}a=l;b=r;
            const auto frame=[&](auto& x,auto& y){return SpectralFrame{{x.data(),ch==2?y.data():nullptr},bins,ch,n,n/overlap,fs,f};};
            const SpectralFrame p=f%2?SpectralFrame{{pre.data(),nullptr},bins,1,n,n/overlap,fs,f}:SpectralFrame{};
            const SpectralFrame e=f%3?SpectralFrame{{ext.data(),nullptr},bins,1,n,n/overlap,fs,f}:SpectralFrame{};
            reference.process(frame(l,r),p,e);optimized.process(frame(a,b),p,e);
            ck(l==a&&r==b);
            for(unsigned i=0;i<24;++i){ck(reference.peak(i)==optimized.peak(i));ck(reference.effectiveSource(i)==optimized.effectiveSource(i));for(unsigned c=0;c<ch;++c)for(unsigned k=0;k<bins;++k)ck(reference.bandAttenuation(i,c,k)==optimized.bandAttenuation(i,c,k));}
            for(unsigned c=0;c<ch;++c)for(unsigned k=0;k<bins;++k)ck(reference.attenuation(c,k)==optimized.attenuation(c,k));
        }
    }
    std::cout<<checks<<" exact checks passed\n";
}
