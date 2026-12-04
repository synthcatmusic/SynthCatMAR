#include "Source/DSP/Analysis/BandAudition.h"
#include <array>
#include <cstdlib>
#include <iostream>
using synthcat::dsp::BandAudition;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
constexpr double pi=3.14159265358979323846;
double measure(double rate,double freq,double centre,double q){
    BandAudition f;f.prepare(rate);double in=0.,out=0.;
    std::array<float,257> x{},r{};unsigned clock=0;
    for(int block=0;block<400;++block){
        for(auto& v:x)v=float(.4*std::sin(2*pi*freq*clock++/rate));
        auto dry=x;r.fill(0.f);f.process(x.data(),r.data(),int(x.size()),true,centre,q);
        for(unsigned j=0;j<x.size();++j){ck(std::isfinite(x[j])&&r[j]==0.f);if(block>=200){in+=double(dry[j])*dry[j];out+=double(x[j])*x[j];}}
    }
    return std::sqrt(out/in);
}
int main(){
 for(double rate:{44100.,48000.,96000.}){
    const auto centre=measure(rate,1000.,1000.,4.);
    ck(std::abs(centre-.5)<.002);
    ck(measure(rate,100.,1000.,4.)<.02);
    ck(measure(rate,8000.,1000.,4.)<.03);
    ck(measure(rate,1500.,1000.,10.)<measure(rate,1500.,1000.,1.));
    BandAudition f;f.prepare(rate);std::array<float,257> x{},r{};x.fill(.25f);r.fill(-.15f);
    const auto a=x,b=r;f.process(x.data(),r.data(),257,false,0.,0.);ck(x==a&&r==b&&!f.active());
    for(int j=0;j<1000;++j){x=a;r=b;f.process(x.data(),r.data(),257,true,j%2?10.:rate,j%2?.1:30.);for(float v:x)ck(std::isfinite(v));}
    for(int j=0;j<10;++j){x=a;r=b;f.process(x.data(),r.data(),257,false,0.,0.);}
    ck(!f.active());x=a;r=b;f.process(x.data(),r.data(),257,false,0.,0.);ck(x==a&&r==b);
    f.process(x.data(),nullptr,257,true,1000.,2.);ck(f.active());f.reset();ck(!f.active());
    x=a;f.process(x.data(),nullptr,257,true,NAN,2.);ck(x==a&&!f.active());
 }
 std::cout<<checks<<" checks passed\n";
}
