#include "Source/GUI/Modules/FineQLayout.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
int main(){
 unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 auto inside=[](LayoutRect r,LayoutRect a){return r.empty()||(r.x>=a.x&&r.y>=a.y&&r.right()<=a.right()&&r.bottom()<=a.bottom());};
 auto overlap=[](LayoutRect a,LayoutRect b){return !a.empty()&&!b.empty()&&a.x<b.right()&&b.x<a.right()&&a.y<b.bottom()&&b.y<a.bottom();};
 for(int w=0;w<=1600;w+=11)for(int h=0;h<=900;h+=13)for(bool inspector:{false,true}){
    const auto layout=bandControlLayout(w,h,inspector,true);const auto island=defaultBandIsland(layout.graph);
    if(!layout.bandSelect.empty()||island.empty())continue;
    for(bool gain:{false,true})for(bool range:{false,true})for(bool order:{false,true}){
      const auto l=islandControlsLayout(island,gain,range,order);
      const LayoutRect parts[]{l.header,l.band,l.enabled,l.mode,l.shape,l.frequencyLabel,l.gainLabel,l.qLabel,l.rangeLabel,l.orderLabel,l.frequency,l.gain,l.q,l.range,l.order};
      for(unsigned i=0;i<15;++i){ck(inside(parts[i],island));for(unsigned j=i+1;j<15;++j)ck(!overlap(parts[i],parts[j]));}
      ck(l.gain.empty()==!gain&&l.gainLabel.empty()==!gain);ck(l.range.empty()==!range&&l.rangeLabel.empty()==!range);
      ck(l.order.empty()==!order&&l.orderLabel.empty()==!order);
      ck(l.frequency.h==islandHeight-67&&l.q.h==islandHeight-67);ck(l.frequency.w>=56&&l.q.w>=56);
      const auto dock=graphFirstLayout(w,h,inspector,true).bandValues;
      const auto d=dockedBandValuesLayout(dock,gain,range,order);
      const LayoutRect dockParts[]{d.frequency,d.gain,d.q,d.order,d.range};
      for(unsigned i=0;i<5;++i){ck(inside(dockParts[i],dock));for(unsigned j=i+1;j<5;++j)ck(!overlap(dockParts[i],dockParts[j]));}
      ck(d.gain.empty()==!gain);ck(d.range.empty()==!range);ck(d.order.empty()==!order);
      ck(l.band.w>50&&l.enabled.w>50&&l.mode.w>70&&l.shape.w>70);
      ck(l.frequencyLabel.x+2==l.frequency.x&&l.qLabel.x+2==l.q.x);
    }
 }
 const LayoutRect island{40,60,320,islandHeight};
 for(bool held:{false,true})for(float x:{39.f,40.f,41.f,200.f,359.f,360.f})for(float y:{59.f,60.f,61.f,100.f,203.f,204.f}){
    const bool inside=held&&x>=40.f&&x<360.f&&y>=60.f&&y<204.f;
    ck(bandIslandOpacity(island,held,x,y)==(inside?islandDragOpacity:1.f));
 }
 ck(bandIslandOpacity({},true,0.f,0.f)==1.f);
 ck(bandIslandOpacity(island,true,100.f,100.f)==.22f);
 ck(bandIslandOpacity(island,false,100.f,100.f)==1.f);
 std::cout<<checks<<" checks passed\n";
}
