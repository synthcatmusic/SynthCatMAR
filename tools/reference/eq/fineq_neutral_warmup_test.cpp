#include "Source/DSP/EQ/BlockLiveSlotEngine.h"
#include "Source/DSP/EQ/InteractiveHybridEQBridge.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u})for(auto shape:{SlotShape::bell,SlotShape::lowShelf,SlotShape::highShelf})for(auto place:{Placement::stereo,Placement::left,Placement::right,Placement::mid,Placement::side}){
    if(ch==1&&place!=Placement::stereo&&place!=Placement::left)continue;
    auto e=std::make_unique<BlockSlotEngine>(),ref=std::make_unique<BlockSlotEngine>();SlotConfiguration c;auto& b=c.slots[0];b.enabled=true;b.shape=shape;b.placement=place;b.hz=80.;b.q=12.;b.gainDb=9.;
    ck(e->configure(fs,ch,c,true)&&ref->configure(fs,ch,c));unsigned clock=0;
    auto signal=[&]{const auto t=double(clock++)/fs;return StereoFrame{.1*std::sin(502.6548245743669*t),ch==2?.07*std::cos(502.6548245743669*t):0.};};
    for(unsigned i=0;i<unsigned(fs*.1);++i){auto x=signal(),y=e->process(x),z=ref->process(x);ck(y.left==z.left&&y.right==z.right);}
    auto neutral=b;neutral.gainDb=0.;PreparedStaticGainSlot p;ck(p.prepare(fs,ch,neutral)&&e->adoptPreparedGainSlot(0,p));
    const auto fade=unsigned(std::llround(fs*.02));
    for(unsigned i=1;i<=fade;++i){auto x=signal(),y=e->process(x),o=ref->process(x);double t=double(i)/fade,w=t*t*(3.-2.*t);
        ck(y.left==(i==fade?x.left:o.left+(x.left-o.left)*w));ck(y.right==(i==fade?x.right:o.right+(x.right-o.right)*w));ck(e->gainEditBusy()==(i<fade));}
    for(unsigned i=0;i<64;++i){auto x=signal(),y=e->process(x);ck(x.left==y.left&&x.right==y.right);}
    ck(e->slotActive(0)&&e->settings().slots[0].gainDb==0.);ck(p.prepare(fs,ch,b)&&e->adoptPreparedGainSlot(0,p));
    const auto total=unsigned(std::llround(fs*.05))+fade;for(unsigned i=1;i<=total;++i){e->process(signal());ck(e->gainEditBusy()==(i<total));}
 }
 // A pole-radius diagnostic, not an absolute signal error bound.
 for(double f:{10.,100.,1000.})for(double q:{1.,30.}){Coeff c;ck(design(48000.,{Shape::bell,f,12.,q,1.},c));const auto disc=std::sqrt(std::complex<double>(c.a1*c.a1-4.*c.a2,0.));const auto radius=std::max(std::abs((-c.a1+disc)*.5),std::abs((-c.a1-disc)*.5));ck(radius>0.&&radius<1.);std::cout<<"pole "<<f<<" Hz Q "<<q<<": 50 ms residual factor "<<std::pow(radius,2400)<<"; -60 dB modal decay ms "<<1000.*std::log(.001)/std::log(radius)/48000.<<'\n';}
 // Diagnostic CPU cost on the direct hybrid bridge; submission excluded.
 for(double fs:{48000.,96000.}){FixedEQConfiguration c;for(unsigned i=0;i<slotCount;++i){auto& b=c.eq.audio.slots[i];auto& d=c.eq.dynamics[i];b.enabled=true;b.hz=60.*std::pow(1.25,double(i));b.gainDb=1.;d.enabled=i%2==1;d.detector.hz=b.hz;d.detector.q=b.q;d.detector.thresholdDb=-35.;d.detector.ratio=2.;}
    auto e=std::make_unique<InteractiveHybridEQBridge>();ck(e->prepare(fs,2,12000,c,true));unsigned clock=0;
    auto run=[&](bool automate){double sum=0.,max=0.;std::array<double,400> times{};for(unsigned block=0;block<times.size();++block){if(automate&&block%4==0){for(unsigned i=0;i<slotCount;++i){auto& b=c.eq.audio.slots[i];b.gainDb=block%8==0?0.:1.;b.q=block%8==0?1.:2.;c.eq.dynamics[i].detector.q=b.q;}ck(e->submit(c)==InteractiveHybridEQBridge::Submit::accepted);}float l[257],r[257];for(unsigned j=0;j<257;++j){l[j]=r[j]=float(.012*std::sin(6283.185307179586*double(clock++)/fs));}float* p[]{l,r};auto start=std::chrono::steady_clock::now();ck(e->process(p,2,257));double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();times[block]=ms;sum+=ms;max=std::max(max,ms);for(unsigned j=0;j<257;++j)ck(std::isfinite(l[j])&&std::isfinite(r[j]));}std::sort(times.begin(),times.end());std::cout<<fs<<" Hz "<<(automate?"automation":"steady")<<" mean/p95/p99/max ms "<<sum/times.size()<<'/'<<times[379]<<'/'<<times[395]<<'/'<<max<<" budget "<<257000./fs<<'\n';};run(false);run(true);
 }
 std::cout<<checks<<" checks passed\n";
}
