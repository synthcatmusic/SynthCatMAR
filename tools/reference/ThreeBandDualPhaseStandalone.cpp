#include "Source/DSP/Dynamics/ThreeBandDualPhaseCore.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <new>
#include <numeric>
#include <random>
using namespace synthcat::dynamics;
using C=ThreeBandDualPhaseCore;using M=C::Mode;using F=C::Frame;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
[[gnu::noinline]] void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
[[gnu::noinline]] void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t)noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
#endif
static unsigned long long checks=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
static bool equal(F a,F b){return a.left==b.left&&a.right==b.right;}
static bool finite(F a){return std::isfinite(a.left)&&std::isfinite(a.right);}
static float blend(float a,float b,double w){return static_cast<float>((1.-w)*double(a)+w*double(b));}
static double maxError=0.;
static void run(double fs,int nc,M initial){
 C c;ThreeBandRoutingCore a,b;ThreeBandHistory ih,fh;ih.prepare(fs);fh.prepare(fs);
 std::array<ThreeBandSettings,3> dyn{};ThreeBandMixSettings mix;
 check(c.prepare(fs,nc,initial,180.,2500.,256,dyn,mix));
 check(a.prepare(fs,nc,M::minimumPhase,180.,2500.,256,dyn,mix)&&b.prepare(fs,nc,M::linearPhase,180.,2500.,256,dyn,mix));
 const auto D=c.latencySamples();check(D==b.latencySamples()&&D==std::size_t(std::llround(fs*.020))+256);
 check(!c.prepare(0.,nc,initial)&&!c.prepare(fs,3,initial)&&!c.prepare(fs,nc,initial,180.,2500.,256,dyn,mix,false,0.));check(c.latencySamples()==D);
 const auto N=unsigned(std::llround(fs*.005));std::vector<F> delay(D+1);std::size_t pos=0;double start=initial==M::linearPhase?1.:0.,target=start,w=start;unsigned age=N;
 auto request=[&](M m){c.request(m);const double t=m==M::linearPhase?1.:0.;if(t!=target){start=w;target=t;age=0;}};
 std::mt19937 gen(231);std::uniform_real_distribution<float> u(-.7f,.7f);unsigned iirEnd=0,firEnd=0,trans=0;
#ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
#endif
 for(unsigned i=0;i<50000;++i){
  if(i==100||i==100+N/3||i==100+N/2||i%3101==0)request(c.requestedMode()==M::linearPhase?M::minimumPhase:M::linearPhase);
  if(i%701==0){for(unsigned k=0;k<3;++k){dyn[k].dynamics={-30.+double((i+k)%12),1.+double((i+k)%8),6.,2.+double((i+k)%12),35.+double((i+k)%60)};dyn[k].mode=(i+k)%2?DetectorMode::Peak:DetectorMode::RMS;dyn[k].link=double((i+k)%11)/10.;mix.bands[k]={double((i+k)%17)-8.,double((i+k)%11)/10.,(i+k)%11==0,(i+k)%13==0};}mix.mix=double(i%11)/10.;c.setDynamicsTargets(dyn);a.setDynamicsTargets(dyn);b.setDynamicsTargets(dyn);c.setMixTargets(mix);a.setMixTargets(mix);b.setMixTargets(mix);const auto lo=150.+double(i%651),hi=1500.+double(i%6501);check(c.setIIRCutoffs(lo,hi)&&a.setIIRCutoffs(lo,hi));}
  if(i==17000||i==23000){request(c.requestedMode()==M::linearPhase?M::minimumPhase:M::linearPhase);c.reset();a.reset();b.reset();ih.reset();fh.reset();std::fill(delay.begin(),delay.end(),F{});pos=0;w=start=target;age=N;}
  const bool bypass=(i/6000)%3==1;c.setRawBypass(bypass);a.setRawBypass(bypass);b.setRawBypass(bypass);
  float x=u(gen),y=nc==1?x:u(gen);if(i%331==0)x=std::numeric_limits<float>::quiet_NaN();if(i%431==0)y=std::numeric_limits<float>::infinity();
  x=std::isfinite(x)?x:0.f;y=nc==1?x:std::isfinite(y)?y:0.f;delay[pos]={x,y};pos=(pos+1)%delay.size();auto d=delay[pos];
  const auto ai=a.process(d.left,d.right),bi=b.process(x,y),ci=c.process(x,y,&ih,&fh);
  if(age<N){++age;w=age==N?target:start+(target-start)*double(age)/N;}
  check(finite(ci));check(std::abs(c.linearWeight()-w)<2e-13);check(c.transitioning()==(age<N));check(c.latencySamples()==D);
  if(nc==1)check(ci.left==ci.right);
  if(age==N){if(w==0.){check(equal(ci,ai));++iirEnd;}else{check(equal(ci,bi));++firEnd;}}
  else{const auto el=std::abs(double(ci.left)-blend(ai.left,bi.left,w)),er=std::abs(double(ci.right)-blend(ai.right,bi.right,w));maxError=std::max({maxError,el,er});check(el<2e-6&&er<2e-6);++trans;}
  if(bypass&&i%6000>unsigned(fs*.020))check(equal(ci,d));
 }
#ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
#endif
 check(iirEnd>0&&firEnd>0&&trans>0);ThreeBandHistory::Latest li,lf;check(ih.readLatest(li)&&fh.readLatest(lf)&&li.end==lf.end);
 C e,f;check(e.prepare(fs,nc,initial)&&f.prepare(fs,nc,initial));std::array<float,129> l{},r{},l0{},r0{};float* ch[]{l.data(),r.data()};
 for(int block=0;block<90;++block){int n=1+(block*37)%129;if(block%7==0){const auto m=e.requestedMode()==M::linearPhase?M::minimumPhase:M::linearPhase;e.request(m);f.request(m);}for(int j=0;j<n;++j){l[j]=l0[j]=u(gen);r[j]=r0[j]=u(gen);}check(e.processBlock(ch,nc,n));for(int j=0;j<n;++j){const auto s=f.process(l0[j],nc==2?r0[j]:l0[j]);check(l[j]==s.left&&(nc==1||r[j]==s.right));}}
 check(!e.processBlock(ch,3,1)&&!e.processBlock(nullptr,nc,1)&&e.processBlock(nullptr,nc,0));
}
static int bench(){
 using Clock=std::chrono::steady_clock;
 std::cout<<"fs,block,engine,repeat,mean_pct,p99_pct,max_pct,over\n";
 for(double fs:{48000.,96000.,192000.})for(int block:{32,256})for(int repeat=0;repeat<4;++repeat)for(int j=0;j<3;++j){const int engine=repeat%2?2-j:j;C c;ThreeBandRoutingCore a;ThreeBandHistory ih,fh;ih.prepare(fs);fh.prepare(fs);std::array<ThreeBandSettings,3> dyn{};for(auto& x:dyn)x.dynamics.ratio=3.;check(c.prepare(fs,2,M::minimumPhase,180.,2500.,256,dyn)&&a.prepare(fs,2,engine==1?M::linearPhase:M::minimumPhase,180.,2500.,256,dyn));std::array<float,256> l{},r{};for(int i=0;i<block;++i){l[i]=float(.5*std::sin(i*.1));r[i]=float(.3*std::cos(i*.21));}std::vector<double> times;times.reserve(700);volatile float sink=0;for(int k=0;k<800;++k){if(k%17==0)c.request(c.requestedMode()==M::linearPhase?M::minimumPhase:M::linearPhase);auto t=Clock::now();for(int i=0;i<block;++i){auto z=engine==2?c.process(l[i],r[i],&ih,&fh):a.process(l[i],r[i],&ih);sink=z.left;}auto dt=std::chrono::duration<double>(Clock::now()-t).count()*fs/block*100.;if(k>=100)times.push_back(dt);} (void)sink;std::sort(times.begin(),times.end());std::cout<<fs<<','<<block<<','<<engine<<','<<repeat<<','<<std::accumulate(times.begin(),times.end(),0.)/times.size()<<','<<times[692]<<','<<times.back()<<','<<std::count_if(times.begin(),times.end(),[](double x){return x>100.;})<<'\n';}
 return 0;
}
int main(int argc,char** argv){if(argc>1&&std::string(argv[1])=="--bench")return bench();
#ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
#endif
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2})for(auto m:{M::minimumPhase,M::linearPhase})run(fs,nc,m);
 std::cout<<checks<<" checks passed; 24 configurations, 1200000 dynamic frames, max oracle difference "<<maxError<<'\n';
}
