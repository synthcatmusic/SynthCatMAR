#include "Source/DSP/EQ/BlockLiveSlotEngine.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u})for(auto shape:{SlotShape::bell,SlotShape::lowShelf,SlotShape::highShelf})for(auto placement:{Placement::stereo,Placement::left,Placement::right,Placement::mid,Placement::side}){
    if(ch==1&&placement!=Placement::stereo&&placement!=Placement::left)continue;
    auto live=std::make_unique<BlockSlotEngine>(),old=std::make_unique<BlockSlotEngine>(),next=std::make_unique<BlockSlotEngine>();
    SlotConfiguration cfg;auto& b=cfg.slots[0];b.enabled=true;b.shape=shape;b.placement=placement;b.hz=1000.;b.gainDb=0.;b.q=2.;
    ck(live->configure(fs,ch,cfg,true)&&old->configure(fs,ch,cfg)&&live->slotActive(0)&&!old->slotActive(0));
    unsigned clock=0;auto signal=[&]{const auto t=double(clock++)/fs;return StereoFrame{.12*std::sin(6283.185307179586*t),ch==2?.09*std::cos(12566.370614359172*t):0.};};
    const unsigned fade=unsigned(std::llround(fs*.02));
    PreparedStaticGainSlot p;
    for(double gain:{6.,-9.,0.,4.}){
        const unsigned warm=gain==0.?0u:unsigned(std::llround(fs*.05));
        auto dest=cfg;auto& t=dest.slots[0];t.gainDb=gain;t.hz=gain>0.?1800.:300.;t.q=4.;
        ck(p.prepare(fs,ch,t)&&next->configure(fs,ch,dest));
        auto wrong=p;wrong.rate=fs+1.;ck(!live->adoptPreparedGainSlot(0,wrong));
        ck(!old->adoptPreparedGainSlot(0,p));ck(live->adoptPreparedGainSlot(0,p));
        ck(live->gainEditBusy()&&!live->adoptPreparedGainSlot(0,p));
        unsigned offset=0;
        while(offset<warm+fade+128){
            const unsigned k=std::min(67u,warm+fade+128-offset);double l[67],r[67],ol[67],orr[67],nl[67],nr[67];
            for(unsigned j=0;j<k;++j){const auto x=signal();l[j]=ol[j]=nl[j]=x.left;r[j]=orr[j]=nr[j]=x.right;}
            ck(live->processBlock(l,ch==2?r:nullptr,k));ck(old->processBlock(ol,ch==2?orr:nullptr,k));ck(next->processBlock(nl,ch==2?nr:nullptr,k));
            for(unsigned j=0;j<k;++j){const auto i=offset+j+1;ck(std::isfinite(l[j])&&std::isfinite(r[j]));
                double w=i<=warm?0.:i>=warm+fade?1.:double(i-warm)/fade;w=w*w*(3.-2.*w);
                const double a=w==1.?nl[j]:ol[j]+(nl[j]-ol[j])*w,c=w==1.?nr[j]:orr[j]+(nr[j]-orr[j])*w;
                ck(l[j]==a);if(ch==2)ck(r[j]==c);
            }offset+=k;
        }
        ck(!live->gainEditBusy()&&live->slotActive(0)&&live->settings().slots[0].gainDb==gain);
        std::swap(old,next);cfg=dest;
    }
    auto final=cfg;final.slots[0].gainDb=0.;ck(p.prepare(fs,ch,final.slots[0]));ck(live->adoptPreparedGainSlot(0,p));live->reset();ck(!live->gainEditBusy());
    auto x=signal();auto y=live->process(x);ck(x.left==y.left&&x.right==y.right);
    auto bad=final.slots[0];bad.q=NAN;ck(!p.prepare(fs,ch,bad)&&!live->adoptPreparedGainSlot(0,p));
 }
 std::cout<<checks<<" checks passed\n";
}
