#include "Source/DSP/Dynamics/ThreeBandRoutingCore.h"
#include <cstring>
#include <cstdlib>
#include <iostream>
#include <random>
#include <iomanip>
#ifdef SYNTHCAT_TRACK_NEW
#include <new>
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
#endif
using namespace synthcat::dynamics;
using R=ThreeBandRoutingCore;using M=R::Mode;
static unsigned long long checks=0;static double worst=0.;
static void checked(bool b,int line){++checks;if(!b){std::cerr<<"FAIL "<<checks<<" line "<<line<<'\n';std::exit(1);}}
#define check(b) checked((b),__LINE__)
static bool bits(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
static float finite(float x){return std::isfinite(x)?x:0.f;}
static float clip(double x){constexpr double f=std::numeric_limits<float>::max();return static_cast<float>(std::clamp(x,-f,f));}
static void near(float a,float b){double e=std::abs(double(a)-b);worst=std::max(worst,e);check(std::isfinite(a)&&e<2e-6);}
static void run(double fs,std::size_t p,int nc,M mode){
 bool linear=mode==M::linearPhase;R a,b,c;ThreeBandMixSettings s;s.mix=0.;
 check(a.prepare(fs,nc,mode,180.,2500.,p)&&b.prepare(fs,nc,mode,180.,2500.,p,{},s)&&c.prepare(fs,nc,mode,180.,2500.,p,{},s,true));
 auto d=a.latencySamples();check(d==(linear?std::size_t(std::llround(fs*.02))+p:0));check(!a.prepare(fs,3,mode)&&a.latencySamples()==d);check(!a.prepare(NAN,nc,mode)&&a.latencySamples()==d);
 check(!a.setIIRCutoffs(149.,2500.)&&!a.submitFIRCutoffs(149.,2500.));
 ThreeBandCrossoverMinimumPhase iir;ThreeBandCrossoverDynamicFIRStaggered fir;check(iir.prepare(fs));if(linear)check(fir.prepare(fs,180.,2500.,p));
 std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.9f,.9f);auto n=2*d+2048;std::vector<float> l(n),r(n);for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}l[3]=-0.f;r[7]=NAN;l[9]=INFINITY;l[13]=std::numeric_limits<float>::max();
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
 #endif
 for(std::size_t i=0;i<n;++i){auto aa=a.process(l[i],r[i]),bb=b.process(l[i],r[i]),cc=c.process(l[i],r[i]);float dl=i<d?0.f:finite(l[i-d]),dr=nc==1?dl:i<d?0.f:finite(r[i-d]);check(bits(cc.left,dl)&&bits(cc.right,dr));
 if(linear)check(bits(aa.left,dl)&&bits(aa.right,dr));else {auto z=iir.process(finite(l[i]),nc==1?finite(l[i]):finite(r[i]));check(bits(aa.left,clip(z.left.low+z.left.mid+z.left.high))&&bits(aa.right,clip(z.right.low+z.right.mid+z.right.high)));}check(bits(aa.left,bb.left)&&bits(aa.right,bb.right));if(nc==1)check(bits(aa.left,aa.right));}
 a.reset();b.reset();c.reset();for(std::size_t i=0;i<d+8;++i){auto y=a.process(0,0),z=c.process(0,0);check(y.left==0.f&&y.right==0.f&&z.left==0.f&&z.right==0.f);}
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
 #endif
 // Static gain oracle: same crossover, independent mixer arithmetic.
 s.mix=.37;s.bands[0].makeupDb=6.;s.bands[0].mix=.7;s.bands[1].mute=true;s.bands[2].makeupDb=-3.;check(a.prepare(fs,nc,mode,180.,2500.,p,{},s));iir.reset();if(linear)fir.reset();for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}
 const double g0=.3+.7*std::pow(10.,6./20.),g2=std::pow(10.,-3./20.);
 for(std::size_t i=0;i<n;++i){float rr=nc==1?l[i]:r[i];std::array<double,3> x{},y{};if(linear){auto z=fir.process(l[i],rr);x={z.left.low,z.left.mid,z.left.high};y={z.right.low,z.right.mid,z.right.high};}else{auto z=iir.process(l[i],rr);x={z.left.low,z.left.mid,z.left.high};y={z.right.low,z.right.mid,z.right.high};}auto expected=[&](auto v,float delayed){double dry=linear?delayed:v[0]+v[1]+v[2];return clip(.63*dry+.37*(v[0]*g0+v[2]*g2));};auto z=a.process(l[i],r[i]);near(z.left,expected(x,i<d?0.f:l[i-d]));near(z.right,expected(y,i<d?0.f:nc==1?l[i-d]:r[i-d]));}
 // Automated compressor/mix/raw bypass and cutoff changes; sample/block equivalence.
 check(a.prepare(fs,nc,mode,180.,2500.,p)&&b.prepare(fs,nc,mode,180.,2500.,p));auto ramp=std::size_t(std::llround(fs*.02)),step=2*ramp+4*p+17;n=8*step;l.resize(n);r.resize(n);for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}l[3]=-0.f;r[5]=NAN;auto bl=l,br=r;
 auto event=[&](R& x,std::size_t k){ThreeBandMixSettings m;std::array<ThreeBandSettings,3> dyn{};for(auto& t:dyn){t.dynamics={-24.,4.,6.,2.,80.};t.link=.5;t.mode=k%2?DetectorMode::Peak:DetectorMode::RMS;}m.bands[0].makeupDb=6.;m.bands[2].solo=k==2;m.bands[1].mute=k==3;m.mix=k==4?0.:.7;m.bypass=k==5;x.setDynamicsTargets(dyn);x.setMixTargets(m);x.setRawBypass(k>=6);if(k==1||k==3){if(linear)check(x.submitFIRCutoffs(k==1?700.:200.,k==1?7000.:2000.));else check(x.setIIRCutoffs(k==1?700.:200.,k==1?7000.:2000.));}};
 for(std::size_t i=0;i<n;){if(i%step==0)event(b,i/step);auto m=std::min({n-i,step-i%step,std::size_t(1+rng()%2048)});float* ptr[]{bl.data()+i,br.data()+i};check(b.processBlock(ptr,nc,int(m)));i+=m;}
 for(std::size_t i=0;i<n;++i){if(i%step==0)event(a,i/step);
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
 #endif
 auto x=a.process(l[i],r[i]);
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
 #endif
 check(bits(x.left,bl[i])&&(nc==1||bits(x.right,br[i])));
 check(std::isfinite(x.left)&&std::isfinite(x.right));
 if(nc==1)check(bits(x.left,x.right));
 if(i>=6*step+ramp)check(bits(x.left,finite(l[i-d]))&&bits(x.right,finite(nc==1?l[i-d]:r[i-d])));}
 a.reset();b.reset();for(std::size_t i=0;i<d+32;++i){auto x=a.process(.25f,-.5f),y=b.process(.25f,-.5f);check(bits(x.left,y.left)&&bits(x.right,y.right));}check(!a.processBlock(nullptr,nc,1)&&a.processBlock(nullptr,nc,0)&&!a.processBlock(nullptr,nc,2049));
}
int main(int argc,char**){
 #ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
 #endif
 unsigned configs=0;for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})for(int nc:{1,2})for(auto mode:{M::minimumPhase,M::linearPhase}){if(argc>1&&((fs!=48000.&&fs!=192000.)||p!=256||nc!=2))continue;run(fs,p,nc,mode);++configs;}
 std::cout<<std::setprecision(12)<<checks<<" checks passed; "<<configs<<" configurations; max routing oracle float error "<<worst<<'\n';
}
