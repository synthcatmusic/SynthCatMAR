#include "FineQViewport.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using synthcat::gui::fineq::Viewport;
int main(){unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 const auto near=[](double a,double b){return std::abs(a-b)<1.e-12;};
 for(int a=0;a<=100;++a)for(double factor:{.01,.5,1.,1.5,2.,4.,8.,100.}){
    const double anchor=a/100.;Viewport v;ck(v.zoom(anchor,factor));ck(v.span()>=Viewport::minimumSpan&&v.span()<=1.);ck(v.start()>=0.&&v.end()<=1.);ck(near(v.toFull(anchor),anchor));
    for(int i=0;i<=100;++i){const double x=i/100.;ck(near(v.toView(v.toFull(x)),x));}
    for(double dx:{-2.,-.3,0.,.3,2.}){auto p=v;ck(p.pan(dx));ck(near(p.span(),v.span()));ck(p.start()>=0.&&p.end()<=1.);ck(near(p.start(),std::clamp(v.start()-dx*v.span(),0.,1.-v.span())));}
 }
 for(int a=0;a<=100;++a)for(double dx:{-1.,-.1,0.,.1,1.})for(double dy:{-1.,-.1,0.,.1,1.}){Viewport v;ck(v.gesture(a/100.,dx,dy));ck(v.start()>=0.&&v.end()<=1.);ck(v.span()>=Viewport::minimumSpan&&v.span()<=1.);v.reset();ck(v.start()==0.&&v.span()==1.);}
 Viewport v;ck(v.zoom(.4,4));auto saved=v;const auto nan=std::numeric_limits<double>::quiet_NaN();ck(!v.zoom(.5,nan));ck(!v.zoom(.5,0));ck(!v.pan(nan));ck(!v.gesture(.5,0,nan));ck(v.start()==saved.start()&&v.span()==saved.span());
 std::cout<<checks<<" checks passed\n";
}
