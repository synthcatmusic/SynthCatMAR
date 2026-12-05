#include "Source/DSP/Dynamics/CompressorSidechainFilter.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
using namespace synthcat::dynamics;
namespace {
constexpr double pi=3.14159265358979323846;
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
void near(double a,double b,double tol){ck(std::isfinite(a)&&std::abs(a-b)<=tol);}
double expected(double fs,double f,double fc,bool hp){
    const double r=std::tan(pi*f/fs)/std::tan(pi*std::clamp(fc,10.,fs*.45)/fs);
    return hp?1./std::sqrt(1.+std::pow(1./r,4.)):1./std::sqrt(1.+std::pow(r,4.));
}
void response(double fs,SidechainFilterSettings s,double f){
    CompressorSidechainFilter filter;filter.prepare(fs,s);
    const int n=int(std::ceil(fs/f*24.)),warm=int(std::ceil(fs/f*16.));
    double xx=0.,yy=0.;
    for(int i=0;i<warm+n;++i){
        const double x=std::sin(2.*pi*f*i/fs);auto y=filter.process(x,0.);
        if(i>=warm){xx+=x*x;yy+=y[0]*y[0];}
        ck(y[1]==0.);
    }
    double gain=1.;if(s.highPass)gain*=expected(fs,f,s.highPassHz,true);if(s.lowPass)gain*=expected(fs,f,s.lowPassHz,false);
    near(std::sqrt(yy/xx),gain,.009);
}
}
int main(){
    std::mt19937 rng(1701);std::uniform_real_distribution<double> sample(-2.,2.);
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
        CompressorSidechainFilter a,b;a.prepare(fs);b.prepare(fs);
        ck(a.latencySamples()==0);ck(std::signbit(a.process(-0.,0.)[0]));
        for(int i=0;i<4096;++i){double l=sample(rng),r=sample(rng);auto y=a.process(l,r);ck(y[0]==l&&y[1]==r);}
        for(auto s:{SidechainFilterSettings{true,false,80.,1200.},SidechainFilterSettings{false,true,80.,1200.},SidechainFilterSettings{true,true,80.,1200.}})
            for(double f:{20.,80.,320.,1200.,2400.})response(fs,s,f);
        a.prepare(fs,{true,true,80.,1200.});b.prepare(fs,{true,true,80.,1200.});
        for(int i=0;i<16000;++i){
            if(i%127==0){const SidechainFilterSettings s{bool(rng()%2),bool(rng()%2),10.+rng()%10000,10.+rng()%40000};a.setTargets(s);b.setTargets(s);}
            double l=sample(rng),r=sample(rng);auto x=a.process(l,r),y=b.process(r,l);
            ck(std::isfinite(x[0])&&std::isfinite(x[1])&&std::abs(x[0])<100.&&std::abs(x[1])<100.);
            ck(x[0]==y[1]&&x[1]==y[0]);
        }
        a.setTargets({false,false,80.,1200.});
        for(int i=0;i<int(std::ceil(fs*.020))+1;++i)a.process(.25,-.5);
        auto x=a.process(.125,-.75);ck(x[0]==.125&&x[1]==-.75);
        a.prepare(fs,{true,true,80.,1200.});
        auto y=a.process(std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity());ck(y[0]==0.&&y[1]==0.);
        a.process(.5,.2);a.reset();b.prepare(fs,{true,true,80.,1200.});ck(a.process(.3,-.4)==b.process(.3,-.4));
    }
    std::cout<<checks<<" checks passed\n";
}
