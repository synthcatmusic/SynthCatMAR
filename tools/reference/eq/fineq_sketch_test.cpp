#include "Source/GUI/Modules/FineQSketch.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double rate:{44100.,48000.,96000.}){
    SketchFit::Curve zero{},target{},other{};
    auto f=fitSketch(zero,rate);ck(f.valid&&f.count==0&&f.rms==0.);
    ck(sketchBell(rate,{1000.,-6.,2.},target));
    f=fitSketch(target,rate);ck(f.valid&&f.count>=1&&f.count<=8&&f.rms<.35&&f.maximum<1.6);
    std::cout<<rate<<" single: "<<f.count<<" bands, rms "<<f.rms<<", max "<<f.maximum<<'\n';
    ck(sketchBell(rate,{3500.,4.,.8},other));for(std::size_t i=0;i<target.size();++i)target[i]+=other[i];
    auto economical=fitSketch(target,rate);ck(economical.valid&&economical.count<=4&&economical.rms<=.35&&economical.maximum<=1.);
    std::cout<<rate<<" mixed default: "<<economical.count<<" bands, rms "<<economical.rms<<", max "<<economical.maximum<<'\n';
    auto one=fitSketch(target,rate,1,0.);f=fitSketch(target,rate,8,0.);ck(one.valid&&f.valid&&f.count<=8&&f.rms<=one.rms&&f.rms<.45);
    std::cout<<rate<<" mixed: "<<f.count<<" bands, rms "<<f.rms<<", max "<<f.maximum<<'\n';
    SketchFit::Curve reconstructed{};for(std::size_t b=0;b<f.count;++b){auto v=f.bands[b];ck(v.hz>=10.&&v.hz<=30000.&&v.q>=.1&&v.q<=30.&&std::abs(v.gain)<=30.);ck(sketchBell(rate,v,other));for(std::size_t i=0;i<other.size();++i)reconstructed[i]+=other[i];}
    for(std::size_t i=0;i<target.size();++i)ck(std::abs(reconstructed[i]-f.response[i])<1.e-8);
    auto repeat=fitSketch(target,rate,8,0.);ck(repeat.response==f.response&&repeat.count==f.count);
    ck(fitSketch(target,rate,0).valid&&fitSketch(target,rate,0).count==0);
    SketchFit::Curve drawn{};
    for(std::size_t i=0;i<drawn.size();++i){const double x=double(i)/(drawn.size()-1);drawn[i]=3.*std::max(0.,1.-std::abs(x-.3)/.14)-5.*std::max(0.,1.-std::abs(x-.65)/.1);}
    auto freehand=fitSketch(drawn,rate);ck(freehand.valid&&freehand.count<=8&&freehand.rms<.5);
    std::cout<<rate<<" sketch: "<<freehand.count<<" bands, rms "<<freehand.rms<<", max "<<freehand.maximum<<'\n';
    SketchFit::Curve narrow{};narrow[80]=3.;auto narrowFit=fitSketch(narrow,rate,8,.35,1.);ck(narrowFit.valid&&narrowFit.count>0);
    target[0]=NAN;ck(!fitSketch(target,rate).valid);target[0]=31.;ck(!fitSketch(target,rate).valid);
    ck(!fitSketch(zero,rate,9).valid);ck(!fitSketch(zero,rate,8,-1.).valid);
 }
 ck(!fitSketch({},0.).valid);std::cout<<checks<<" checks passed\n";
}
