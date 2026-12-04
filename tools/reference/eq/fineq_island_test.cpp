#include "Source/GUI/Modules/FineQLayout.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
int main(){
 unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 auto contains=[](LayoutRect a,LayoutRect b){return b.x>=a.x&&b.y>=a.y&&b.right()<=a.right()&&b.bottom()<=a.bottom();};
 for(int w=0;w<=1600;w+=11)for(int h=0;h<=900;h+=13)for(bool inspector:{false,true}){
    const auto dock=bandControlLayout(w,h,inspector,false),floating=bandControlLayout(w,h,inspector,true);
    const auto full=graphFirstLayout(w,h,inspector,false);const auto initial=defaultBandIsland(full.graph);
    ck(dock.graph.w==floating.graph.w);ck(floating.graph.h>=dock.graph.h);
    if(initial.empty()){ck(floating.graph.h==dock.graph.h);ck(floating.bandSelect.h==dock.bandSelect.h);continue;}
    ck(floating.graph.h==full.graph.h&&floating.bandSelect.empty()&&floating.bandValues.empty());
    ck(contains(full.graph,initial));ck(initial.w>=320&&initial.w<=400&&initial.h==islandHeight);
    for(int x:{-10000,0,w/2,w,10000})for(int y:{-10000,0,h/2,h,10000}){
        const auto moved=placeBandIsland(full.graph,x,y);ck(contains(full.graph,moved));ck(moved.w==initial.w&&moved.h==initial.h);
        ck(moved.x>=full.graph.x+6&&moved.right()<=full.graph.right()-6);ck(moved.y>=full.graph.y+6&&moved.bottom()<=full.graph.bottom()-6);
        const auto same=placeBandIsland(full.graph,moved.x,moved.y);ck(same.x==moved.x&&same.y==moved.y);
    }
 }
 auto l=bandControlLayout(556,398,false,true);ck(l.bandSelect.empty()&&!defaultBandIsland(l.graph).empty());
 l=bandControlLayout(556,398,true,true);ck(!l.bandSelect.empty());
 std::cout<<checks<<" checks passed\n";
}
