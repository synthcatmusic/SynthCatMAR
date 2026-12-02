#include "Source/DSP/Dynamics/ThreeBandMixCore.h"
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <random>
#include <new>
#include <cstring>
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
unsigned long long checks=0;double worst=0.;
void check(bool yes){++checks;if(!yes){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
// Independent closed-form ramps, direct soft-knee law and separate six-lane recurrence.
struct Ramp {
 double start=0.,target=0.;unsigned age=1,length=1;
 double value()const{return age>=length?target:start+(target-start)*double(age)/length;}
 void set(double x,unsigned n){if(x!=target){start=value();target=x;length=n;age=0;}}
 double tick(){if(age<length)++age;return value();}
 void snap(){age=length;}
};
double bounded(double x,double lo,double hi,double fallback){return std::isfinite(x)?std::min(hi,std::max(lo,x)):fallback;}
struct Oracle {
 double fs;unsigned n;std::array<Ramp,7> c{};std::array<double,6> reduction{};std::array<double,2> power{};
 explicit Oracle(double rate):fs(rate),n(unsigned(std::llround(rate*.02))){}
 void set(const ThreeBandSettings& s){const auto& d=s.dynamics;std::array<double,7> v{{bounded(d.thresholdDb,-80,0,-18),1./bounded(d.ratio,1,40,2)-1.,bounded(d.kneeDb,0,24,6),-std::expm1(-1000./(fs*bounded(d.attackMs,.01,1000,10))),-std::expm1(-1000./(fs*bounded(d.releaseMs,1,5000,100))),s.mode==DetectorMode::RMS?1.:0.,bounded(s.link,0,1,1)}};for(unsigned i=0;i<7;++i)c[i].set(v[i],n);}
 void reset(){for(auto& x:c)x.snap();reduction={};power={};}
 StereoGain process(double l,double r){
  std::array<double,7> q{};for(unsigned k=0;k<7;++k)q[k]=c[k].tick();
  std::array<double,2> x{std::min(std::abs(l),1e6),std::min(std::abs(r),1e6)};std::array<double,2> rms{};const double alpha=-std::expm1(-1000./(fs*30.));
  for(unsigned k=0;k<2;++k){power[k]=std::max(0.,power[k]+alpha*(x[k]*x[k]-power[k]));if(power[k]<1e-24)power[k]=0.;rms[k]=std::sqrt(power[k]);}
  std::array<double,6> levels{x[0],x[1],std::max(x[0],x[1]),rms[0],rms[1],std::max(rms[0],rms[1])};
  for(unsigned k=0;k<6;++k){double t=20.*std::log10(std::clamp(levels[k],1e-12,1e6))-q[0],w=q[2],goal=0.;if(w==0.||t>=w/2.)goal=q[1]*std::max(0.,t);else if(t>-w/2.)goal=q[1]*(t+w/2.)*(t+w/2.)/(2.*w);const double a=goal<reduction[k]?q[3]:q[4];reduction[k]=std::min(0.,reduction[k]+a*(goal-reduction[k]));if(std::abs(reduction[k])<1e-12)reduction[k]=0.;}
  auto gain=[&](unsigned k){double peak=(1-q[6])*reduction[k]+q[6]*reduction[2],rmsDb=(1-q[6])*reduction[k+3]+q[6]*reduction[5];return std::pow(10.,((1-q[5])*peak+q[5]*rmsDb)/20.);};return {gain(0),gain(1)};
 }
};
using Targets=std::array<ThreeBandSettings,3>;
Targets settings(unsigned event){Targets s{};for(unsigned k=0;k<3;++k){auto& a=s[k];if(event%9==0)continue;unsigned t=(event+k*3)%9;a.dynamics={-8.-7.*t,1.+3.*t,double((t*3)%25),.1+double(t)*1.5,10.+t*40.};a.link=double(t)/8.;a.mode=(t%2)?DetectorMode::RMS:DetectorMode::Peak;if(t==7)a.dynamics={NAN,INFINITY,-INFINITY,NAN,NAN};if(t==8){a.dynamics={-100.,100.,99.,0.,6000.};a.link=NAN;}}return s;}
bool bits(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
void compare(const ThreeBandFrame& a,const ThreeBandFrame& b){for(unsigned k=0;k<3;++k){const auto& x=a.bands[k];const auto& y=b.bands[k];check(x.inputLeft==y.inputLeft&&x.inputRight==y.inputRight&&x.outputLeft==y.outputLeft&&x.outputRight==y.outputRight&&x.gain.left==y.gain.left&&x.gain.right==y.gain.right);}}
void run(double fs,size_t partition){
 ThreeBandDynamicsCore a,b;ThreeBandMixCore mixA,mixB;const auto initial=settings(1);check(a.prepare(fs,180.,2500.,partition,initial)&&b.prepare(fs,180.,2500.,partition,initial)&&mixA.prepare(fs,2,180.,2500.,partition,initial)&&mixB.prepare(fs,2,180.,2500.,partition,initial));
 const size_t latency=a.latencySamples();check(latency==size_t(std::llround(fs*.02))+partition);check(!a.prepare(fs,180.,2500.,64)&&a.latencySamples()==latency);
 const size_t step=unsigned(std::llround(fs*.02))/3+7,n=latency+step*24;std::vector<float> l(n),r(n),ml(n),mr(n);std::vector<ThreeBandFrame> block(n);std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.9f,.9f);
 for(size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng)*.23f;if(i%173==0)l[i]=1.7f;if(i%231==0)r[i]=-.9f;}l[3]=NAN;r[7]=INFINITY;ml=l;mr=r;
 std::array<Oracle,3> ref{Oracle(fs),Oracle(fs),Oracle(fs)};for(unsigned k=0;k<3;++k){ref[k].set(initial[k]);ref[k].reset();}
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
 #endif
 for(size_t i=0;i<n;){const auto s=settings(unsigned(i/step));b.setDynamicsTargets(s);mixB.setDynamicsTargets(s);check(!b.processBlock(nullptr,r.data()+i,block.data()+i,1));const size_t count=std::min({n-i,step-i%step,size_t(1+rng()%2048)});check(b.processBlock(l.data()+i,r.data()+i,block.data()+i,count));float* ptr[]{ml.data()+i,mr.data()+i};check(mixB.processBlock(ptr,2,int(count)));i+=count;}
 for(size_t i=0;i<n;++i){const auto s=settings(unsigned(i/step));a.setDynamicsTargets(s);mixA.setDynamicsTargets(s);for(unsigned k=0;k<3;++k)ref[k].set(s[k]);const auto y=a.process(l[i],r[i]);compare(y,block[i]);auto m=mixA.process(l[i],r[i]);check(bits(m.left,ml[i])&&bits(m.right,mr[i]));
  for(unsigned k=0;k<3;++k){const auto& band=y.bands[k];const auto g=ref[k].process(band.inputLeft,band.inputRight);double err=std::max(std::abs(g.left-band.gain.left),std::abs(g.right-band.gain.right));worst=std::max(worst,err);check(err<2e-10&&band.gain.left>=0.&&band.gain.left<=1.&&band.gain.right>=0.&&band.gain.right<=1.);}
 }
 a.reset();b.reset();mixA.reset();mixB.reset();for(auto& x:ref)x.reset();for(size_t i=0;i<latency+23;++i){auto x=a.process(.7f,-.2f);compare(x,b.process(.7f,-.2f));auto y=mixA.process(.7f,-.2f),z=mixB.process(.7f,-.2f);check(bits(y.left,z.left)&&bits(y.right,z.right));for(unsigned k=0;k<3;++k){auto g=ref[k].process(x.bands[k].inputLeft,x.bands[k].inputRight);check(std::abs(g.left-x.bands[k].gain.left)<2e-10&&std::abs(g.right-x.bands[k].gain.right)<2e-10);}}
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
 #endif
}
}
int main(){
 #ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
 #endif
 ThreeBandDynamicsCore empty;empty.setDynamicsTargets(settings(1));check(empty.latencySamples()==0&&!empty.processBlock(nullptr,nullptr,nullptr,0));
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(size_t p:{128u,256u,512u})run(fs,p);
 std::cout<<std::setprecision(12)<<checks<<" checks passed (18 configurations); max oracle gain error "<<worst<<'\n';
}
