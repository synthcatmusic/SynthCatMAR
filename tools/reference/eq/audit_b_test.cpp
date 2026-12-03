#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <iostream>
#include <cstdlib>
#include <cstring>
#include <chrono>
using namespace synthcat::eq;
unsigned checks=0;
void check(bool v,const char* s){++checks;if(!v){std::cerr<<"FAIL "<<s<<" #"<<checks<<'\n';std::exit(1);}}
using C=AutomaticEQHostController;
void stable(C& c,const AutomaticHostControls& h){c.observe(h);c.observe(h);}
void feed(C& c,C& ref,unsigned frames,unsigned& offset){while(frames){unsigned n=std::min(frames,127u);float l[127],r[127],a[127],b[127];for(unsigned i=0;i<n;++i){l[i]=a[i]=.2f*std::sin(.13*(offset+i));r[i]=b[i]=.1f*std::cos(.27*(offset+i));}float* p[]{l,r};float* q[]{a,b};auto key=[](int,unsigned)noexcept{return KeyPair{};};check(c.processFloat(p,2,n,key)&&ref.processFloat(q,2,n,key),"process");for(unsigned i=0;i<n;++i)check(l[i]==a[i]&&r[i]==b[i],"unchanged audio");offset+=n;frames-=n;}}
void inactive(double fs,int phase,bool spectral){C c,ref;AutomaticHostControls h;h.budgetChoice=2;h.fixed.base.phase=float(phase);h.fixed.base.bands[0][enabled]=1;h.fixed.base.bands[0][gain]=-6;h.fixed.global[spectralEnabled]=spectral?1:0;check(c.prepare(fs,2,h)&&ref.prepare(fs,2,h),"prepare");auto a=h;unsigned off=0;feed(c,ref,13000,off);
 for(unsigned i=0;i<20;++i){a.fixed.spectral[1][spCut]=float(i+1);a.fixed.spectral[1][spSource]=float(i%3);if(!spectral)a.fixed.global[spectralFFT]=float(i%4);if(phase!=2)a.fixed.global[linearResolution]=float(i%3);stable(c,a);check(c.getStatus()==C::Status::ready&&c.acceptedRevision()==i+2&&c.requestedBank().revision==1,"dormant change accepted without bank");feed(c,ref,137,off);}
 auto bad=a;bad.fixed.spectral[1][spHigh]=-1;stable(c,bad);check(c.getStatus()==C::Status::rejected&&c.requestedBank().revision==1,"invalid dormant rejected");stable(c,a);check(c.getStatus()==C::Status::ready&&c.requestedBank().revision==1,"recovery no bank");
 a.fixed.global[spectralEnabled]=1;a.fixed.global[spectralFFT]=1;a.fixed.spectral[1][spEnabled]=1;stable(c,a);stable(ref,a);check(c.requestedBank().revision==2&&ref.requestedBank().revision==2,"enable uses latest saved config");feed(c,ref,2*12000+unsigned(.071*fs)+4096,off);check(c.activeBank().revision==2,"new bank active");
 a.fixed.spectral[1][spCut]=3;stable(c,a);stable(ref,a);check(c.requestedBank().revision==3,"active spectral change rebuilds");feed(c,ref,2*12000+unsigned(.071*fs)+4096,off);
}
void keyCalls(){for(unsigned phase=0;phase<3;++phase)for(bool dyn:{false,true})for(unsigned sp=0;sp<3;++sp){if(phase==2&&dyn)continue;FixedEQConfiguration c;c.mode=static_cast<HostEQMode>(phase);c.eq.audio.slots[0].enabled=true;c.eq.audio.slots[0].gainDb=-4;c.eq.dynamics[0].enabled=dyn;c.eq.dynamics[0].source=KeySource::external;c.spectralEnabled=sp!=0;c.spectral[0].enabled=sp!=0;c.spectral[0].source=sp==2?KeySource::external:KeySource::internal;FixedLatencyEQBridge b;check(b.prepare(48000,2,c),"key prepare");unsigned calls=0;float l[257]{},r[257]{};float* p[]{l,r};check(b.processFloat(p,2,257,[&](int i,unsigned extra)noexcept{++calls;check(i>=0&&i<257,"offset");check(extra==(phase==2?b.baseLatency():0),"prefix");return KeyPair{{.1,.2,2},{.3,.4,2}};}),"key process");check(calls==((dyn||sp==2)?257u:0u),"one read per required sample");}}
int main(){for(double fs:{44100.,96000.})for(int phase=0;phase<3;++phase)for(bool spectral:{false,true})inactive(fs,phase,spectral);keyCalls();std::cout<<"PASS checks="<<checks<<'\n';}
