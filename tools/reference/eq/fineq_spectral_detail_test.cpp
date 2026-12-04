#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::eq;
unsigned long long checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 for(double fs:{48000.,96000.})for(unsigned fft:{0u,3u})for(unsigned ch:{1u,2u}){
    AutomaticHostControls raw;raw.budgetChoice=2;raw.fixed.global[spectralFFT]=float(fft);raw.fixed.global[spectralOverlap]=1;
    raw.fixed.spectral[0][spEnabled]=1;
    for(unsigned i:{7u,19u}){auto& b=raw.fixed.base.bands[i];b[enabled]=1;b[hz]=i==7?750.f:6000.f;b[q]=2.f;b[range]=-18.f;b[attack]=.01f;b[release]=1.f;raw.fixed.nodeModes[i]=1;}
    FixedEQConfiguration cfg;ck(decodeUnifiedHostControls(raw.fixed,fs,ch,cfg),"decode");ck(cfg.spectralNodeLane[7]==1&&cfg.spectralNodeLane[19]==2,"identity");
    auto a=std::make_unique<AutomaticEQHostController>(),b=std::make_unique<AutomaticEQHostController>();ck(a->prepare(fs,ch,raw)&&b->prepare(fs,ch,raw),"prepare");
    auto snap=std::make_unique<EQDisplaySnapshot>();ck(a->tryReadDisplay(*snap)&&snap->spectralDetailSlot==slotCount,"initial invalid");
    StagedSpectralEngine oracle7,oracle19;
    auto only7=cfg.spectral,only19=cfg.spectral;only7[2].enabled=false;only19[1].enabled=false;
    ck(oracle7.prepare(fs,cfg.fft,cfg.overlap,ch,only7)&&oracle19.prepare(fs,cfg.fft,cfg.overlap,ch,only19),"independent lanes");
    unsigned clock=0;
    auto feed=[&](unsigned slot,unsigned total){a->selectSpectralDetail(slot);
      for(unsigned off=0;off<total;){const unsigned n=std::min(64u,total-off);float l[64],r[64],ll[64],rr[64];double x[64],y[64],xx[64],yy[64];
        for(unsigned j=0;j<n;++j){double t=clock++/fs;l[j]=ll[j]=float(.3*std::sin(6.283185307179586*750*t)+.3*std::sin(6.283185307179586*6000*t));r[j]=rr[j]=float(.15*std::sin(6.283185307179586*750*t)+.25*std::cos(6.283185307179586*6000*t));x[j]=xx[j]=l[j];y[j]=yy[j]=r[j];}
        float* p[]{l,r};float* q[]{ll,rr};
        ck(a->processFloat(p,ch,int(n),[](int,unsigned)noexcept{return KeyPair{};})&&b->processFloat(q,ch,int(n),[](int,unsigned)noexcept{return KeyPair{};}),"process");
        for(unsigned j=0;j<n;++j)ck(l[j]==ll[j]&&(ch==1||r[j]==rr[j]),"bit exact audio");
        ck(oracle7.process(x,ch==2?y:nullptr,n)&&oracle19.process(xx,ch==2?yy:nullptr,n),"oracle process");
        if(a->tryReadDisplay(*snap)&&snap->spectralDetailSlot<slotCount){ck(snap->spectralDetailSlot==slot,"selected slot identity");ck(snap->spectral.frames>0&&snap->spectral.bins==cfg.fft/2+1,"valid bins");float peak=0;
          const auto& oracle=slot==7?oracle7:oracle19;ck(snap->spectral.frames==oracle.frameCount(),"completed frame coherence");
          for(unsigned k=0;k<snap->spectral.bins;++k){const auto v=snap->spectralDetail[k];float combined=snap->spectral.attenuation[0][k];if(ch==2)combined=std::max(combined,snap->spectral.attenuation[1][k]);ck(std::isfinite(v)&&v>=0&&v<=combined,"individual bounded by combined");peak=std::max(peak,v);
            const auto& t=oracle.telemetry();double ref=t.attenuation(0,k);if(ch==2)ref=std::max(ref,t.attenuation(1,k));ck(v==float(ref),"independent lane exact");}
          ck(peak==snap->spectralNodePeak[slot],"peak coherence");
        }off+=n;
      }
      ck(snap->spectralDetailSlot==(slot==7||slot==19?slot:slotCount),"latest selected or absent");
    };
    feed(7,32768);ck(snap->spectralNodePeak[7]>1.f,"first active");const auto first=snap->spectralDetail;
    feed(19,16384);ck(snap->spectralNodePeak[19]>1.f&&snap->spectralDetail!=first,"distinct node");
    feed(0,8192);feed(slotCount,8192);feed(7,8192);
    a->reset();b->reset();ck(a->tryReadDisplay(*snap)&&snap->spectralDetailSlot==slotCount&&snap->spectral.frames==0,"reset invalidates");
    ck(a->latencySamples()==12000&&a->activeBank().revision==1,"PDC and bank unchanged");
 }
 std::cout<<checks<<" checks passed\n";
}
