#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::eq;
int main(){
 unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 using C=AutomaticEQHostController;using S=C::Status;
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u}){
  auto c=std::make_unique<C>();AutomaticHostControls a;a.budgetChoice=2;
  a.fixed.spectral[0][spEnabled]=1; // reserved, but legacy master off
  auto& b=a.fixed.base.bands[7];b[enabled]=1;b[hz]=750;b[q]=2;b[range]=-18;b[attack]=.01f;b[release]=1;
  ck(c->prepare(fs,ch,a));ck(c->latencySamples()==12000);
  auto n=a;n.fixed.nodeModes[7]=1;ck(!(n==a));ck(!sameEffectiveHostRequest(n,a));
  FixedEQConfiguration cfg;ck(decodeUnifiedHostControls(n.fixed,fs,ch,cfg));ck(cfg.spectralEnabled&&cfg.spectralNodeLane[7]==1&&!cfg.spectral[0].enabled);
  c->observe(n);c->observe(n);ck(c->acceptedRevision()==2&&c->getStatus()==S::ready);
  auto snap=std::make_unique<EQDisplaySnapshot>();ck(c->tryReadDisplay(*snap)&&!snap->spectralNodeActive[7]);
  unsigned clock=0;auto feed=[&](unsigned total){for(unsigned off=0;off<total;off+=257){float l[257],r[257];const unsigned len=std::min(257u,total-off);for(unsigned i=0;i<len;++i){const double t=double(clock++)/fs;l[i]=r[i]=float(.3*std::sin(6.283185307179586*750*t)+.3*std::sin(6.283185307179586*6000*t));}float* p[]{l,r};ck(c->processFloat(p,ch,int(len),[](int,unsigned)noexcept{return KeyPair{};}));for(unsigned i=0;i<len;++i)ck(std::isfinite(l[i])&&(ch==1||l[i]==r[i]));}};
  feed(2*12000+unsigned(fs*.071)+8192);ck(c->activeBank().revision==c->requestedBank().revision);ck(c->tryReadDisplay(*snap));ck(snap->spectralNodeActive[7]&&snap->spectralNodePeak[7]>1.f&&snap->spectral.bandPeak[0]==0&&snap->spectral.bandPeak[1]==0&&snap->spectral.frames>0);ck(snap->latency==12000);
  auto changed=n;changed.fixed.spectral[1][spEnabled]=1;ck(!sameEffectiveHostRequest(n,changed));c->observe(changed);c->observe(changed);ck(c->acceptedRevision()==3);feed(2*12000+unsigned(fs*.071)+8192);ck(c->tryReadDisplay(*snap)&&snap->spectralNodeActive[7]&&snap->spectralNodePeak[7]>1.f&&snap->spectral.bandPeak[2]==0.f);
  auto overflow=changed;for(auto& r:overflow.fixed.spectral)r[spEnabled]=1;c->observe(overflow);c->observe(overflow);ck(c->getStatus()==S::rejected&&c->acceptedRevision()==3);
  auto off=changed;off.fixed.nodeModes[7]=0;c->observe(off);c->observe(off);ck(c->getStatus()==S::ready&&c->acceptedRevision()==4);feed(2*12000+unsigned(fs*.071)+8192);ck(c->tryReadDisplay(*snap)&&!snap->spectralNodeActive[7]&&snap->spectral.bins==0&&snap->latency==12000);
  a.budgetChoice=0;ck(c->prepare(fs,ch,a));n.budgetChoice=0;c->observe(n);c->observe(n);ck(c->getStatus()==S::needsPrepare&&c->latencySamples()==0&&c->acceptedRevision()==1);
 }
 std::cout<<checks<<" checks passed\n";
}
