#include "Source/DSP/Dynamics/ThreeBandAdaptivePhaseMix.h"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <random>
#include <string>
#include <vector>
using M=synthcat::dynamics::ThreeBandAdaptivePhaseMix;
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
void test(int fs,M::Policy p){M m,n;check(m.prepare(fs,p));check(n.prepare(fs,p));check(m.latencySamples()==0);const int len=int(std::llround(fs*.005)),wait=int(std::llround(fs*.015));const double cap=p==M::Policy::bounded6dB?1.9952623149688795:p==M::Policy::linear?1.:1.4125375446227544;
 std::mt19937 gen(49);std::uniform_real_distribution<double> u(-.7,.7);
#ifdef SYNTHCAT_TRACK_NEW
tracking=true;allocations=0;
#endif
 for(int i=0;i<50000;++i){if(i%1731==0){m.request(true);n.request(true);}if(i%1731==310){m.request(false);n.request(false);}if(i==25100){m.reset();n.reset();}M::Frame a{u(gen),u(gen)},b{u(gen),u(gen)};if(i%7==0){b=a;}if(i%13==0){a[1]=a[0];b[1]=b[0];}if(i%11==0)b={-a[0],-a[1]};if(i%17==0)a={0.,0.};auto y=m.process(a,b),z=n.process(a,b);double w=m.linearWeight(),g=m.correctionGain();check(y==z);check(w>=0.&&w<=1.);check(g>=1.&&g<=cap);for(int c=0;c<2;++c){check(std::isfinite(y[c]));check(std::abs(y[c])<=cap*std::max(std::abs(a[c]),std::abs(b[c]))+1.e-14);if(w==0.)check(y[c]==a[c]);if(w==1.)check(y[c]==b[c]);}if(a==b)check(std::abs(y[0]-g*a[0])<1.e-14);if(a[0]==a[1]&&b[0]==b[1])check(y[0]==y[1]);}
 m.reset();for(int i=0;i<wait;++i)m.process({.5,.5},{-.5,-.5});m.request(true);int count=0;while(m.pending()&&count<=wait+len){m.process({.5,.5},{-.5,-.5});++count;}check(count==(p==M::Policy::quietBounded3dB?wait+len-1:len));check(m.linearWeight()==1.);
 m.reset();m.request(true);count=0;while(m.pending()&&count<=wait+len){m.process({},{});++count;}check(count==len);check(m.linearWeight()==1.);
 m.reset();for(int i=0;i<wait;++i)m.process({.5,.5},{-.5,-.5});m.request(true);m.process({.5,.5},{-.5,-.5});m.request(false);count=0;while(m.pending()&&count<=wait+len){m.process({.5,.5},{-.5,-.5});++count;}check(count<=len);check(m.linearWeight()==0.);
 // Exact identity with a coherent history; exact opposition cannot be rescued at midpoint.
 m.reset();for(int i=0;i<wait;++i)m.process({.5,.5},{.5,.5});m.request(true);for(int i=0;i<wait+len;++i){auto y=m.process({.5,.5},{.5,.5});check(y[0]==.5&&y[1]==.5);}
 m.reset();for(int i=0;i<wait;++i)m.process({.5,.5},{-.5,-.5});m.request(true);double smallest=1.;for(int i=0;i<wait+len;++i){auto q=m.process({.5,.5},{-.5,-.5});smallest=std::min(smallest,std::abs(q[0]));}check(smallest<=cap/len+1.e-12);
 m.reset();auto y=m.process({NAN,INFINITY},{0.,0.});check(y==M::Frame{});
#ifdef SYNTHCAT_TRACK_NEW
tracking=false;check(allocations==0);
#endif
}
int replay(const char* in,const char* out,int fs,bool reverse){std::ifstream f(in,std::ios::binary);std::ofstream o(out,std::ios::binary);if(!f||!o)return 2;std::array<M,4> mixers;for(int j=0;j<4;++j)if(!mixers[j].prepare(fs,static_cast<M::Policy>(j),reverse))return 3;float row[6];int i=0,start=int(std::llround(fs*.3));while(f.read(reinterpret_cast<char*>(row),sizeof row)){for(auto& m:mixers){if(i==start)m.request(!reverse);auto y=m.process({row[2],row[3]},{row[4],row[5]});double result[]{y[0],y[1],m.linearWeight(),m.correctionGain()};o.write(reinterpret_cast<const char*>(result),sizeof result);}++i;}return o?0:4;}
void bench(){std::cout<<"fs,block,policy,mean_pct,p99_pct,max_pct,over\n";for(int fs:{48000,96000,192000})for(int block:{32,256})for(int p:{0,1,2,3}){M m;m.prepare(fs,static_cast<M::Policy>(p));std::vector<double> times;times.reserve(2000);volatile double sink=0.;std::array<M::Frame,256>a{},b{};for(int j=0;j<256;++j){a[j]={std::sin(j*.12),std::cos(j*.1)};b[j]={-a[j][0],-.9*a[j][1]};}for(int k=0;k<2100;++k){auto begin=std::chrono::steady_clock::now();for(int j=0;j<block;++j){if(j==0)m.request(k%2==0);sink=m.process(a[j],b[j])[0];}double dt=std::chrono::duration<double>(std::chrono::steady_clock::now()-begin).count()*fs/block*100.;if(k>=100)times.push_back(dt);} (void)sink;std::sort(times.begin(),times.end());double sum=0;for(double v:times)sum+=v;std::cout<<fs<<','<<block<<','<<p<<','<<sum/times.size()<<','<<times[1979]<<','<<times.back()<<','<<std::count_if(times.begin(),times.end(),[](double x){return x>100.;})<<'\n';}}
int main(int argc,char** argv){if(argc==2&&std::string(argv[1])=="--bench"){bench();return 0;}if(argc==5)return replay(argv[1],argv[2],std::atoi(argv[3]),std::atoi(argv[4])!=0);
#ifdef SYNTHCAT_TRACK_NEW
void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* ptr=f(8);tracking=false;::operator delete(ptr);check(allocations==1);
#endif
M invalid;check(!invalid.prepare(NAN,M::Policy::linear));for(int fs:{44100,48000,88200,96000,176400,192000})for(int p=0;p<4;++p)test(fs,static_cast<M::Policy>(p));std::cout<<checks<<" checks passed\n";}
