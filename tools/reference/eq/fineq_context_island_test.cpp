#include "Source/GUI/Modules/FineQLayout.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
int main(){
 unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 auto distance=[](LayoutRect r,int x,int y){double dx=std::max({double(r.x)-x,0.,double(x)-r.right()}),dy=std::max({double(r.y)-y,0.,double(y)-r.bottom()});return dx*dx+dy*dy;};
 for(int w=300;w<=1000;w+=13)for(int h=100;h<=600;h+=11){
    LayoutRect g{42,95,w,h};auto initial=defaultBandIsland(g);
    for(int i=0;i<=10;++i)for(int j=0;j<=10;++j){int x=g.x+w*i/10,y=g.y+h*j/10;auto r=contextualBandIsland(g,x,y);
        if(initial.empty()){ck(r.empty());continue;}
        ck(r.w==initial.w&&r.h==initial.h);ck(r.x>=g.x+6&&r.right()<=g.right()-6&&r.y>=g.y+6&&r.bottom()<=g.bottom()-6);
        const double d=distance(r,x,y);bool safePossible=false;
        for(int a:{g.x,g.right()})for(int b:{g.y,g.bottom()})safePossible|=distance(placeBandIsland(g,a,b),x,y)>=256.;
        ck(!safePossible||d>=256.);
        auto again=contextualBandIsland(g,x,y);ck(again.x==r.x&&again.y==r.y);
    }
 }
 std::cout<<checks<<" checks passed\n";
}
