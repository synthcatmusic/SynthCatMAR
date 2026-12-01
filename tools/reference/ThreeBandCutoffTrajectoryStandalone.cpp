#include "Source/DSP/Dynamics/ThreeBandCutoffTrajectory.h"
#include "Source/DSP/Dynamics/ThreeBandCrossoverDynamicFIRStaggered.h"
#include "Source/DSP/Dynamics/ThreeBandCrossoverFFT.h"
#include <cstdlib>
#include <iostream>
#include <random>
#include <iomanip>
using namespace synthcat::dynamics;
using T=ThreeBandCutoffTrajectory;
static unsigned long long checks=0;
static double worst=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
struct Fake { bool accept=true; T::Cutoffs last{}; unsigned count=0; bool submit(double l,double h){if(!accept)return false;last={l,h};++count;return true;} };
int main(){
 T planner;Fake f;check(!planner.pump(f));check(!planner.setTarget({NAN,2500}));check(!planner.reset({180,8001}));
 check(planner.reset({150,1500})&&planner.setTarget({800,8000}));
 for(unsigned i=0;i<650;++i){auto old=planner.lastAccepted();f.accept=false;check(!planner.pump(f)&&planner.lastAccepted().low==old.low&&planner.lastAccepted().high==old.high);f.accept=true;check(planner.pump(f));auto a=planner.lastAccepted();check(std::abs(a.low-old.low)<=10&&std::abs(a.high-old.high)<=10&&a.low>=old.low&&a.high>=old.high);}
 check(!planner.pending()&&f.count==650&&f.last.low==800&&f.last.high==8000);
 std::mt19937 rng(31);std::uniform_real_distribution<double> lo(150,800),hi(1500,8000);
 for(unsigned i=0;i<10000;++i){if(i%13==0)check(planner.setTarget({lo(rng),hi(rng)}));auto a=planner.lastAccepted();auto target=planner.requested();f.accept=i%3!=0;auto did=planner.pump(f);auto b=planner.lastAccepted();check(std::abs(a.low-b.low)<=10.000000000001&&std::abs(a.high-b.high)<=10.000000000001);check(std::abs(b.low-target.low)<=std::abs(a.low-target.low)&&std::abs(b.high-target.high)<=std::abs(a.high-target.high));if(!did)check(a.low==b.low&&a.high==b.high);}
 check(planner.setTarget({173.123,1723.456}));f.accept=true;for(int i=0;i<651&&planner.pending();++i)check(planner.pump(f));check(!planner.pending()&&planner.lastAccepted().low==173.123&&planner.lastAccepted().high==1723.456);
 // Actual staggered engine: three consecutive <=10 Hz moves, queued producer retry.
 // Independent fixed-filter oracles with analytic adoption/fade timing.
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u}){
  ThreeBandCrossoverDynamicFIRStaggered d;T path;check(d.prepare(fs,180,2500,p));check(path.reset({180,2500})&&path.setTarget({205.5,2476.25}));
  std::array<ThreeBandCrossoverFFT,4> refs;double lows[]{180,190,200,205.5},highs[]{2500,2490,2480,2476.25};for(int k=0;k<4;++k)check(refs[k].prepare(fs,lows[k],highs[k],p));
  auto fade=d.fadeSamples(),lat=d.latencySamples();std::array<std::size_t,3> start{};start[0]=p+2*p+p/2;for(int k=1;k<3;++k)start[k]=((start[k-1]+fade+p-1)/p)*p+2*p+p/2;
  auto count=start[2]+fade+lat+3*p;std::vector<float> x(count);std::uniform_real_distribution<float> u(-1,1);for(auto& a:x)a=u(rng);x[7]=NAN;
  unsigned submitted=0;
  for(std::size_t i=0;i<count;++i){if(path.pending()&&path.pump(d))++submitted;auto y=d.process(x[i],x[i]);std::array<ThreeBandCrossoverFFT::Bands,4> a;for(int k=0;k<4;++k)a[k]=refs[k].process(x[i]);int k=i<start[1]?0:i<start[2]?1:2;double w=i<start[k]?0.:std::min(1.,double(i-start[k]+1)/fade);auto lerp=[&](double l,double r){return l+(r-l)*w;};auto expected=ThreeBandCrossoverFFT::Bands{lerp(a[k].low,a[k+1].low),lerp(a[k].mid,a[k+1].mid),lerp(a[k].high,a[k+1].high)};double dry=i<lat||!std::isfinite(x[i-lat])?0.:x[i-lat];for(auto z:{y.left,y.right}){double e=std::max({std::abs(z.low-expected.low),std::abs(z.mid-expected.mid),std::abs(z.high-expected.high)});worst=std::max(worst,e);check(e<2e-12);check(std::abs(z.low+z.mid+z.high-dry)<2e-12);}}
  check(submitted==3&&!path.pending());
 }
 std::cout<<std::setprecision(12)<<checks<<" checks, max oracle error "<<worst<<"\n";
}
