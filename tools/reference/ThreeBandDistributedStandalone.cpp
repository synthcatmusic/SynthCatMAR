#include "Source/DSP/Dynamics/ThreeBandCrossoverDistributed.h"
#include "Source/DSP/Dynamics/ThreeBandCrossoverShared.h"
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <new>
#include <random>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
namespace {
#ifdef SYNTHCAT_DISTRIBUTED_8
using Core=ThreeBandCrossoverDistributed8;
#else
using Core=ThreeBandCrossoverDistributed;
#endif
using Bands=Core::Bands;
unsigned long long checks=0;double worst=0.,reconstruction=0.,directWorst=0.,previousWorst=0.;
void check(bool yes){++checks;if(!yes){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
struct Ramp {
 double start=0.,target=0.;unsigned age=1,length=1;
 double value()const{return age>=length?target:start+(target-start)*double(age)/length;}
 void set(double x,unsigned n){x=std::clamp(x,0.,1.);if(x!=target){start=value();target=x;age=0;length=n;}}
 double tick(){if(age<length)++age;return value();}
};
const Core::Anchor a{150.,1500.},b{800.,8000.};
std::array<double,2> targets(std::size_t k){switch(k%12){case 0:return {0.,0.};case 1:return {1.,.2};case 2:return {.4,1.};case 3:return {.9,.1};case 4:return {1.,1.};case 5:return {1.,1.};case 6:return {1.,1.};case 7:return {-.2,1.4};case 8:return {0.,0.};case 9:return {0.,0.};case 10:return {0.,0.};default:return {.6,.3};}}
bool exact(Bands x,Bands y){return x.low==y.low&&x.mid==y.mid&&x.high==y.high;}
double error(Bands x,Bands y){return std::max({std::abs(x.low-y.low),std::abs(x.mid-y.mid),std::abs(x.high-y.high)});}
void run(double fs,std::size_t p){
 Core sample,block;ThreeBandCrossoverShared previous;ThreeBandCrossoverFFT x,y;
 check(previous.prepare(fs,a,b,p)&&sample.prepare(fs,a,b,p)&&block.prepare(fs,a,b,p)&&x.prepare(fs,a.lowHz,a.highHz,p)&&y.prepare(fs,b.lowHz,b.highHz,p));
 const auto ramp=static_cast<unsigned>(std::llround(fs*.02));const auto d=sample.latencySamples();check(d==ramp+p);
 check(!sample.prepare(fs,a,b,64)&&!sample.prepare(fs,a,b,p,NAN,0.)&&sample.latencySamples()==d);
 const auto step=ramp/2+13;const std::size_t n=d+step*24;std::vector<float> in(n);std::vector<Bands> out(n);
 std::mt19937 rng(61);std::uniform_real_distribution<float> u(-1.,1.);for(auto& v:in)v=u(rng);in[3]=NAN;in[8]=INFINITY;in[9]=-0.f;
 Ramp l,h;
#ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
#endif
 for(std::size_t i=0;i<n;){const auto t=targets(i/step);check(block.setTargets(t[0],t[1]));check(!block.setTargets(NAN,0.)&&!block.processBlock(nullptr,nullptr,1)&&block.processBlock(nullptr,nullptr,0)&&!block.processBlock(in.data(),out.data(),2049));const auto count=std::min({n-i,step-i%step,std::size_t(1+rng()%2048)});check(block.processBlock(in.data()+i,out.data()+i,count));i+=count;}
 for(std::size_t i=0;i<n;++i){const auto t=targets(i/step);check(sample.setTargets(t[0],t[1])&&previous.setTargets(t[0],t[1]));l.set(t[0],ramp);h.set(t[1],ramp);const auto z=sample.process(in[i]),v=x.process(in[i]),w=y.process(in[i]);const double g=l.tick(),j=h.tick(),lo=(1-g)*v.low+g*w.low,up=(1-j)*(v.low+v.mid)+j*(w.low+w.mid);const double dry=i<d?0.:std::isfinite(in[i-d])?in[i-d]:0.;const Bands ref{lo,up-lo,dry-up};const double e=error(z,ref),r=std::abs(z.low+z.mid+z.high-dry);worst=std::max(worst,e);reconstruction=std::max(reconstruction,r);check(e<1e-11&&r<1e-11);check(exact(z,out[i]));const double pe=error(z,previous.process(in[i]));previousWorst=std::max(previousWorst,pe);check(pe<1e-11);if(g==0.&&j==0.)check(error(z,v)<1e-11);if(g==1.&&j==1.)check(error(z,w)<1e-11);}
 sample.reset();block.reset();for(std::size_t i=0;i<d+100;++i){const auto z=sample.process(0),v=block.process(0);check(exact(z,v)&&exact(z,{}));}
#ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
#endif
}
// Independent direct convolution against both anchor FIRs (not the same FFT engine).
void direct(double fs,std::size_t p){Core c;ThreeBandCrossoverReference x,y;check(c.prepare(fs,a,b,p)&&x.prepare(fs,a.lowHz,a.highHz)&&y.prepare(fs,b.lowHz,b.highHz));const auto n=c.latencySamples()*2+1500;std::vector<Bands> aa(p+1),bb(p+1);std::size_t pos=0;std::mt19937 rng(19);std::uniform_real_distribution<float> u(-.5f,.5f);Ramp l,h;const unsigned len=unsigned(std::llround(fs*.02));for(std::size_t i=0;i<n;++i){const float v=i==3?1.f:u(rng);const auto t=targets(i/377);check(c.setTargets(t[0],t[1]));l.set(t[0],len);h.set(t[1],len);aa[pos]=x.process(v);bb[pos]=y.process(v);pos=(pos+1)%aa.size();const auto z=c.process(v),f=aa[pos],g=bb[pos];const double j=l.tick(),k=h.tick(),lo=(1-j)*f.low+j*g.low,up=(1-k)*(f.low+f.mid)+k*(g.low+g.mid),dry=f.low+f.mid+f.high;const double e=error(z,{lo,up-lo,dry-up});directWorst=std::max(directWorst,e);check(e<1e-10);}}
}
int main(){
#ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
#endif
 Core empty;check(!empty.setTargets(0.,0.)&&!empty.processBlock(nullptr,nullptr,0)&&exact(empty.process(1),{}));
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})run(fs,p);
 direct(44100.,128);direct(192000.,512);
 std::cout<<std::setprecision(12)<<checks<<" checks passed; max blend error "<<worst<<"; reconstruction error "<<reconstruction<<"; previous error "<<previousWorst<<"; direct FIR error "<<directWorst<<'\n';
}
