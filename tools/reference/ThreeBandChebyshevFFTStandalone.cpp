#include "Source/DSP/Dynamics/ThreeBandChebyshevFFT.h"
#include "Source/DSP/Dynamics/ThreeBandTimeVaryingFIR.h"
#include <iostream>
#include <iomanip>
#include <random>
#include <cstdlib>
#include <new>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned long long allocations=0;}
[[gnu::noinline]] void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
static unsigned long long checks=0,exact=0;static double worst=0.,recon=0.,directWorst=0.;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
static double finite(float x){return std::isfinite(x)?x:0.;}
using Stereo=ThreeBandChebyshevFFT::Stereo;
static std::array<double,6> values(Stereo y){return {y.left.low,y.left.mid,y.left.high,y.right.low,y.right.mid,y.right.high};}
static void run(double fs,std::size_t p){
 ThreeBandChebyshevFFT a;ThreeBandTimeVaryingFIR ref;check(a.prepare(fs,180,2500,p)&&ref.prepare(fs,180,2500,5));
 const auto m=ref.latencySamples();check(a.latencySamples()==m+p);check(!a.prepare(fs,180,2500,64)&&a.latencySamples()==m+p);
 const auto interval=m/2+17,n=interval*7+m+p;std::vector<float> l(n),r(n);std::vector<Stereo> out(n),blocks(n);std::vector<ThreeBandTimeVaryingFIR::Stereo> expected(n);std::vector<ThreeBandTimeVaryingFIR::Cutoffs> hz(n);
 std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.7f,.7f);for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng);}l[3]=NAN;r[7]=INFINITY;
 auto targets=[&](std::size_t i){const auto k=i/interval;return std::array<double,2>{k%2?150.:800.,k%2?1500.:8000.};};
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=true;allocations=0;
 #endif
 for(std::size_t i=0;i<n;++i){const auto t=targets(i);check(a.setTargets(t[0],t[1]));check(ref.setTargets(t[0],t[1]));out[i]=a.process(l[i],r[i]);expected[i]=ref.process(l[i],r[i]);hz[i]=ref.currentCutoffs();}
 check(!a.setTargets(NAN,2500)&&!a.setTargets(180,9000));a.setTargets(180,2500);a.reset();
 for(std::size_t i=0;i<n;){const auto t=targets(i);check(a.setTargets(t[0],t[1]));check(!a.processBlock(nullptr,r.data()+i,blocks.data()+i,1));const auto k=std::min({n-i,interval-i%interval,std::size_t(1+rng()%2048)});check(a.processBlock(l.data()+i,r.data()+i,blocks.data()+i,k));i+=k;}
 #ifdef SYNTHCAT_TRACK_NEW
 tracking=false;check(allocations==0);
 #endif
 for(std::size_t i=0;i<n;++i){const auto v=values(out[i]);check(v==values(blocks[i]));const auto d=m+p;const auto dl=i>=d?finite(l[i-d]):0.,dr=i>=d?finite(r[i-d]):0.;const auto er=std::max(std::abs(v[0]+v[1]+v[2]-dl),std::abs(v[3]+v[4]+v[5]-dr));recon=std::max(recon,er);check(er<1e-14);
  const auto q=i>=p?expected[i-p]:ThreeBandTimeVaryingFIR::Stereo{};const auto w=values({q.left,q.right});for(unsigned j=0;j<6;++j){const auto e=std::abs(v[j]-w[j]);worst=std::max(worst,e);check(e<1.6e-4);}
  if(i>=p&&i%97==0){const auto k=i-p;ThreeBandCrossoverReference f;check(f.prepare(fs,hz[k].low,hz[k].high));const auto conv=[&](const std::vector<float>& in,const std::vector<double>& h){double sum=0;for(std::size_t j=0;j<=2*m&&j<=k;++j)sum+=finite(in[k-j])*h[std::min(j,2*m-j)];return sum;};const double al=conv(l,f.lowerHalf()),bl=conv(l,f.upperHalf()),ar=conv(r,f.lowerHalf()),br=conv(r,f.upperHalf());const std::array<double,6> e{al,bl-al,dl-bl,ar,br-ar,dr-br};for(unsigned j=0;j<6;++j){const auto z=std::abs(v[j]-e[j]);directWorst=std::max(directWorst,z);++exact;check(z<1.6e-4);}}
 }
 std::cout<<fs<<','<<p<<','<<a.bankBytes()<<'\n';
}
int main(int argc,char** argv){
 #ifdef SYNTHCAT_TRACK_NEW
 void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
 #endif
 ThreeBandChebyshevFFT e;check(!e.setTargets(180,2500)&&!e.processBlock(nullptr,nullptr,nullptr,0));
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})if(argc==1||(fs==48000&&p==256)||(fs==192000&&p==128))run(fs,p);
 (void)argv;std::cout<<std::setprecision(12)<<checks<<" checks passed; exact band samples "<<exact<<"; max vs f7 "<<worst<<"; max exact "<<directWorst<<"; reconstruction "<<recon<<'\n';
}
