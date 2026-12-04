#include "Source/GUI/Modules/FineQMatch.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
using namespace synthcat::eq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double fs:{8000.,44100.,48000.,96000.,384000.}){
    MatchProfile a,b;a.rate=b.rate=fs;
    for(std::size_t i=0;i<a.power.size();++i)a.power[i]=1.e-4*(1.+.2*std::sin(double(i)*.07));
    for(std::size_t i=0;i<a.points;++i)ck(matchCellEdge(fs,i)<matchCellEdge(fs,i+1)&&matchCellEdge(fs,i)<=matchFrequency(fs,i)&&matchFrequency(fs,i)<=matchCellEdge(fs,i+1));
    b=a;for(auto& x:b.power)x*=.01;
    auto t=buildMatchTarget(a,b);ck(t.valid&&t.reliable==a.points&&std::abs(t.levelOffsetDb+20.)<1.e-10);
    auto flat=fitMatch(t);ck(flat.valid&&flat.count==0&&flat.rms<1.e-10);
    for(auto shape:{Shape::bell,Shape::lowShelf,Shape::highShelf})for(double gain:{-6.,6.}){
        Settings s{shape,1000.,gain,1.,1.};MatchProfile::Curve curve{};ck(matchBandResponse(fs,s,curve));
        b=a;for(std::size_t i=0;i<b.points;++i)b.power[i]*=std::pow(10.,curve[i]/10.)*4.;
        t=buildMatchTarget(a,b,1.,12.,0.);ck(t.valid);auto f=fitMatch(t);ck(f.valid&&f.count>0&&f.count<=8&&f.rms<=f.initialRms);ck(f.rms<.75);
        MatchProfile::Curve actual{};for(std::size_t j=0;j<f.count;++j){Coeff c;ck(design(fs,f.bands[j],c)&&stable(c));MatchProfile::Curve v;ck(matchBandResponse(fs,f.bands[j],v));for(std::size_t i=0;i<v.size();++i)actual[i]+=v[i];}
        for(std::size_t i=0;i<actual.size();++i)ck(std::abs(actual[i]-f.response[i])<1.e-12&&std::abs(actual[i])<=18.);
        auto g=estimateMatchGain(a,f.response);ck(g.valid&&!g.limited);double before=0.,after=0.;for(std::size_t i=0;i<a.points;++i){before+=a.power[i];after+=a.power[i]*std::pow(10.,(f.response[i]+g.db)/10.);}ck(std::abs(10.*std::log10(after/before))<1.e-10);
        auto loud=b;for(auto& x:loud.power)x*=.1;auto same=buildMatchTarget(a,loud,1.,12.,0.);for(std::size_t i=0;i<a.points;++i)ck(std::abs(t.db[i]-same.db[i])<1.e-10);
        std::cout<<fs<<" Hz shape "<<int(shape)<<" gain "<<gain<<" rms "<<f.initialRms<<" -> "<<f.rms<<", bands "<<f.count<<", compensation "<<g.db<<'\n';
    }
    // A real time-domain oracle: separately measured coherent-ish tones at
    // cell centres, then sum their powers. No response() in the measurement.
    b=a;MatchProfile::Curve desired{};ck(matchBandResponse(fs,{Shape::bell,1000.,6.,1.,1.},desired));
    for(std::size_t i=0;i<b.points;++i)b.power[i]*=std::pow(10.,desired[i]/10.);
    auto f=fitMatch(buildMatchTarget(a,b,1.,12.,0.));ck(f.valid&&f.count>0);
    MatchProfile probe;probe.rate=fs;double measuredBefore=0.,measuredAfter=0.;
    for(std::size_t i=32;i<probe.points;i+=32){
        probe.power[i]=1.e-3;std::array<Section,MatchFit::capacity> sections{};
        for(std::size_t k=0;k<f.count;++k){Coeff c;ck(design(fs,f.bands[k],c)&&sections[k].set(c));}
        const double hz=matchFrequency(fs,i),omega=6.283185307179586*hz/fs;
        double in=0.,out=0.;const unsigned warm=unsigned(fs*.5),length=unsigned(fs*.5);
        for(unsigned n=0;n<warm+length;++n){const double x=std::sqrt(.002)*std::sin(omega*n);double y=x;for(std::size_t k=0;k<f.count;++k)y=sections[k].process(y);if(n>=warm){in+=x*x;out+=y*y;}}
        measuredBefore+=in/length;measuredAfter+=out/length;ck(std::abs(10.*std::log10(out/in)-f.response[i])<.025);
    }
    auto measured=estimateMatchGain(probe,f.response);ck(measured.valid&&std::abs(10.*std::log10(measuredAfter/measuredBefore)+measured.db)<.025);
    ck(fitMatch(buildMatchTarget(a,b,0.)).count==0);auto noBands=fitMatch(buildMatchTarget(a,b),0);ck(noBands.valid&&noBands.count==0&&noBands.rms==noBands.initialRms);
    b=a;for(std::size_t i=20;i<40;++i)b.power[i]=0.;t=buildMatchTarget(a,b);ck(t.valid&&t.reliable==141);for(std::size_t i=20;i<40;++i)ck(t.weight[i]==0.&&t.db[i]==0.);
    b=a;for(std::size_t i=0;i<b.points/2;++i)b.power[i]*=1.e4;t=buildMatchTarget(a,b,.5,3.);ck(t.valid);for(double x:t.db)ck(std::abs(x)<=3.);
    b=a;b.power.fill(0.);ck(!buildMatchTarget(a,b).valid);b.power[40]=1.;ck(!buildMatchTarget(a,b).valid);
    b=a;b.power[0]=NAN;ck(!buildMatchTarget(a,b).valid);b=a;b.rate=fs+1.;ck(!buildMatchTarget(a,b).valid);
    ck(!buildMatchTarget(a,a,1.1).valid&&!buildMatchTarget(a,a,1.,0.).valid);
    MatchProfile::Curve v{};v.fill(6.);auto g=estimateMatchGain(a,v);ck(g.valid&&std::abs(g.db+6.)<1.e-12);g=estimateMatchGain(a,v,3.);ck(g.valid&&g.limited&&g.db==-3.);
    v[3]=NAN;ck(!estimateMatchGain(a,v).valid);a.power.fill(0.);ck(!estimateMatchGain(a,{}).valid);
 }
 std::cout<<checks<<" checks passed\n";
}
