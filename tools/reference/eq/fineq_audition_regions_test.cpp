#include "Source/DSP/Analysis/BandAudition.h"
#include <array>
#include <cstdlib>
#include <iostream>
using namespace synthcat::dsp;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
constexpr double pi=3.14159265358979323846;
double measure(double rate,double freq,AuditionRegion region,double q=4.){
    BandAudition f;f.prepare(rate);double in=0.,out=0.;
    std::array<float,257> x{},r{};unsigned clock=0;
    for(int block=0;block<400;++block){
        for(auto& v:x)v=float(.4*std::sin(2*pi*freq*clock++/rate));
        auto dry=x;r.fill(0.f);f.process(x.data(),r.data(),int(x.size()),true,1000.,q,region);
        for(unsigned j=0;j<x.size();++j){ck(std::isfinite(x[j])&&r[j]==0.f);if(block>=200){in+=double(dry[j])*dry[j];out+=double(x[j])*x[j];}}
    }
    return std::sqrt(out/in);
}
int main(){
 using R=AuditionRegion;
 const std::array<R,10> expected{R::band,R::low,R::high,R::low,R::high,R::band,R::band,R::band,R::band,R::band};
 for(unsigned i=0;i<expected.size();++i)ck(auditionRegion(i)==expected[i]);
 for(double rate:{44100.,48000.,96000.}){
    auto low=measure(rate,100.,R::low),high=measure(rate,8000.,R::high);
    ck(low>.49&&low<.501);ck(high>.49&&high<.501);
    ck(measure(rate,8000.,R::low)<.015);ck(measure(rate,100.,R::high)<.006);
    ck(std::abs(measure(rate,1000.,R::low)-.5/std::sqrt(2.))<.002);
    ck(std::abs(measure(rate,1000.,R::high)-.5/std::sqrt(2.))<.002);
    ck(std::abs(measure(rate,1000.,R::band)-.5)<.002);
    ck(std::abs(measure(rate,100.,R::low,.1)-low)<1.e-9);
    BandAudition f;f.prepare(rate);std::array<float,257> x{},r{};x.fill(.25f);r.fill(-.15f);
    const auto a=x,b=r;f.process(x.data(),r.data(),257,false,0.,0.);ck(x==a&&r==b&&!f.active());
    for(int j=0;j<1000;++j){x=a;r=b;f.process(x.data(),r.data(),257,true,j%2?10.:rate,j%2?.1:30.,expected[unsigned(j)%10]);for(unsigned k=0;k<x.size();++k)ck(std::isfinite(x[k])&&std::isfinite(r[k])&&std::abs(x[k])<10.f&&std::abs(r[k])<10.f);}
    for(int j=0;j<10;++j){x=a;r=b;f.process(x.data(),r.data(),257,false,0.,0.);}
    ck(!f.active());x=a;r=b;f.process(x.data(),r.data(),257,false,0.,0.);ck(x==a&&r==b);
    f.process(x.data(),nullptr,257,true,1000.,2.,R::low);ck(f.active());f.reset();ck(!f.active());
 }
 std::cout<<checks<<" checks passed\n";
}
