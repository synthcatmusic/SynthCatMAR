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
    for(bool gain:{false,true})for(bool range:{false,true}){
      const auto l=islandControlsLayout(island,gain,range);
      const LayoutRect parts[]{l.header,l.band,l.enabled,l.mode,l.shape,l.frequencyLabel,l.gainLabel,l.qLabel,l.rangeLabel,l.frequency,l.gain,l.q,l.range};
      for(unsigned i=0;i<13;++i){ck(inside(parts[i],island));for(unsigned j=i+1;j<13;++j)ck(!overlap(parts[i],parts[j]));}
      ck(l.gain.empty()==!gain&&l.gainLabel.empty()==!gain);ck(l.range.empty()==!range&&l.rangeLabel.empty()==!range);
      ck(l.frequency.h>=80&&l.q.h>=80);ck(l.frequency.w>=70&&l.q.w>=70);
      ck(l.band.w>50&&l.enabled.w>50&&l.mode.w>70&&l.shape.w>70);
      ck(l.frequencyLabel.x+2==l.frequency.x&&l.qLabel.x+2==l.q.x);
    }
 }
 std::cout<<checks<<" checks passed\n";
}
