#include "Source/DSP/Dynamics/CompressorBlockCore.h"
#include <cstdlib>
#include <iostream>
#include <random>
#include <vector>
using namespace synthcat::dynamics;
namespace {
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
void run(double fs,int nc,int delay,DetectorMode mode,double mix){
    constexpr int length=16000;
    std::mt19937 rng(1701);
    std::vector<float> l(length),r(length),a(length),b(length),kl(length),kr(length);
    for(int i=0;i<length;++i){
        l[i]=float(int(rng()%2001)-1000)/1000.f;r[i]=float(int(rng()%2001)-1000)/1000.f;
        kl[i]=float(int(rng()%2001)-1000)/1000.f;kr[i]=float(int(rng()%2001)-1000)/1000.f;
    }
    a=l;b=r;
    const CompressorSettings s{-24.,4.,6.,2.,100.,1.};
    const CompressorMixSettings m{3.,mix,.6,mode};
    CompressorBlockCore core;CompressorMixCore reference;
    ck(!core.prepare(fs,nc,s,30.,m,-1));ck(core.latencySamples()==0);
    ck(!core.prepare(fs,nc,s,30.,m,CompressorLookahead::samplesFor(fs,20.)+1));ck(core.latencySamples()==0);
    ck(core.prepare(fs,nc,s,30.,m,delay));ck(core.latencySamples()==delay);
    reference.prepare(fs,s,30.,m);
    for(int i=0;i<length;){
        const int n=std::min(length-i,1+int(rng()%2048));
        float* p[]{a.data()+i,b.data()+i};
        int calls=0;
        ck(core.processWithDetector(p,nc,n,[&](int j,float left,float right) noexcept {
            ck(j==calls++&&left==l[i+j]&&right==(nc==1?l[i+j]:r[i+j]));
            return std::array<double,2>{kl[i+j],kr[i+j]};
        }));
        ck(calls==n);StereoGain minimum{1.,1.};
        for(int j=i;j<i+n;++j){
            const float dl=j<delay?0.f:l[j-delay],dr=nc==1?dl:j<delay?0.f:r[j-delay];
            const auto v=reference.process(dl,dr,kl[j],kr[j]);
            ck(a[j]==v.left);if(nc==2)ck(b[j]==v.right);else ck(b[j]==r[j]);
            if(mix==0.){ck(a[j]==dl);if(nc==2)ck(b[j]==dr);}
            minimum.left=std::min(minimum.left,v.wetGain.left);minimum.right=std::min(minimum.right,v.wetGain.right);
        }
        ck(core.lastMinimumGain().left==minimum.left&&core.lastMinimumGain().right==minimum.right);
        i+=n;
    }
    CompressorHistory::Snapshot history;
    ck(core.readHistory(history));const int frames=int(std::llround(fs*.010));
    ck(history.count==unsigned(length/frames));
    for(unsigned bin=0;bin<history.count;++bin){
        float il=0.,ir=0.,ol=0.,orr=0.;
        for(int j=int(bin)*frames;j<int(bin+1)*frames;++j){
            if(j>=delay){il=std::max(il,std::abs(l[j-delay]));ir=std::max(ir,std::abs(nc==1?l[j-delay]:r[j-delay]));}
            ol=std::max(ol,std::abs(a[j]));orr=std::max(orr,std::abs(nc==1?a[j]:b[j]));
        }
        const auto& v=history.bins[bin];ck(v.input[0]==il&&v.input[1]==ir&&v.output[0]==ol&&v.output[1]==orr);
    }
    core.reset();ck(core.latencySamples()==delay);ck(core.readHistory(history)&&history.count==0);
    for(int i=0;i<=delay;++i){float u=i==0?.125f:0.f,v=0.f;float* p[]{&u,&v};ck(core.process(p,nc,1));if(i<delay)ck(u==0.f);}
}
}
int main(){
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.})
        for(int nc:{1,2})for(auto mode:{DetectorMode::Peak,DetectorMode::RMS})for(double mix:{0.,.5,1.})
            for(double ms:{0.,5.,20.})run(fs,nc,CompressorLookahead::samplesFor(fs,ms),mode,mix);
    // Same sustained transient, compared at its first programme sample.
    CompressorBlockCore direct,ahead;const CompressorSettings s{-24.,4.,0.,5.,100.,0.};
    const int delay=480;ck(direct.prepare(48000.,1,s));ck(ahead.prepare(48000.,1,s,30.,{},delay));
    float first=0.f,anticipated=0.f;
    for(int i=0;i<=delay;++i){float a=.5f,b=.5f;float* p[]{&a};float* q[]{&b};ck(direct.process(p,1,1)&&ahead.process(q,1,1));if(i==0)first=a;if(i==delay)anticipated=b;else ck(b==0.f);}
    ck(anticipated>0.f&&anticipated<first*.5f);
    std::cout<<checks<<" checks passed; first sample: "<<first<<" -> "<<anticipated<<'\n';
}
