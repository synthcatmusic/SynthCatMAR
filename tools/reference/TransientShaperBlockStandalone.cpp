#include "Source/DSP/Dynamics/TransientShaperBlockCore.h"
#include <array>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_WRAP_ALLOC
#include <new>
namespace {thread_local bool tracking=false;thread_local unsigned allocations=0;void note(){if(tracking)++allocations;}}
extern "C" {
void* __real_malloc(std::size_t);void* __real_calloc(std::size_t,std::size_t);void* __real_realloc(void*,std::size_t);void* __real_aligned_alloc(std::size_t,std::size_t);
void* __wrap_malloc(std::size_t n){note();return __real_malloc(n);}
void* __wrap_calloc(std::size_t a,std::size_t b){note();return __real_calloc(a,b);}
void* __wrap_realloc(void* p,std::size_t n){note();return __real_realloc(p,n);}
void* __wrap_aligned_alloc(std::size_t a,std::size_t n){note();return __real_aligned_alloc(a,n);}
}
void* operator new(std::size_t n){note();if(auto* p=__real_malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
namespace {
unsigned long long checks=0;
void check(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
bool bits(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
void verify(double fs,int nc){
    constexpr int n=32768,interval=4096;
    std::vector<float> l(n),r(n),refL(n),refR(n);std::vector<double> gain(n);
    std::mt19937 rng(801);std::uniform_real_distribution<float>d(-2,2);
    for(int i=0;i<n;++i){l[i]=d(rng);r[i]=d(rng)*.3f;}
    l[5]=std::numeric_limits<float>::quiet_NaN();r[7]=std::numeric_limits<float>::infinity();l[9]=-0.f;r[11]=std::numeric_limits<float>::max();l[13]=std::numeric_limits<float>::denorm_min();
    const auto originalR=r;
    const std::array<TransientSettings,8> settings{{{6,-4},{-9,8},{12,-12},{0,0},{4,6},{4,6},{-100,100},{0,0}}};
    TransientShaperBlockCore b;TransientShaperCore ref;
    check(!b.process(nullptr,nc,0));check(!b.prepare(fs,3));check(!b.prepare(0,nc));check(!b.prepare(std::numeric_limits<double>::quiet_NaN(),nc));
    check(b.prepare(fs,nc,settings[0]));ref.prepare(fs,settings[0]);check(b.latencySamples()==0);
    for(int i=0;i<n;++i){if(i%interval==0){ref.setTargets(settings[i/interval]);if(i==interval*4)ref.reset();}auto y=ref.process(l[i],nc==1?l[i]:r[i]);refL[i]=y.left;refR[i]=y.right;gain[i]=y.gainDb;}
#ifdef SYNTHCAT_WRAP_ALLOC
    allocations=0;tracking=true;
#endif
    bool valid=true;
    for(int i=0;i<n;){
        if(i%interval==0){b.setTargets(settings[i/interval]);if(i==interval*4)b.reset();}
        const auto before=b.lastGainRange();float sentinel=123.f;float* alias[]{&sentinel,&sentinel};float* missing[]{&sentinel,nullptr};
        valid=valid&&b.process(nullptr,nc,0)&&!b.process(nullptr,nc,1)&&!b.process(alias,nc,-1)&&!b.process(alias,nc,2049)&&!b.process(alias,3-nc,1);
        if(nc==2)valid=valid&&!b.process(alias,nc,1)&&!b.process(missing,nc,1);
        valid=valid&&sentinel==123.f&&b.lastGainRange().minimumDb==before.minimumDb&&b.lastGainRange().maximumDb==before.maximumDb;
        const int boundary=(i/interval+1)*interval;
        const int size=std::min(boundary-i,1+static_cast<int>(rng()%2048));float* p[]{l.data()+i,r.data()+i};
        valid=b.process(p,nc,size)&&valid;
        const auto range=b.lastGainRange();auto mm=std::minmax_element(gain.begin()+i,gain.begin()+i+size);
        valid=valid&&range.minimumDb==*mm.first&&range.maximumDb==*mm.second;i+=size;
    }
    b.reset();
#ifdef SYNTHCAT_WRAP_ALLOC
    tracking=false;check(allocations==0);
#endif
    check(valid);check(b.lastGainRange().minimumDb==0.&&b.lastGainRange().maximumDb==0.);
    for(int i=0;i<n;++i){check(std::isfinite(l[i])&&bits(l[i],refL[i]));check(bits(r[i],nc==1?originalR[i]:refR[i]));}
    check(b.prepare(fs,nc));float a=-0.f,c=.75f;float* p[]{&a,&c};check(b.process(p,nc,1));check(bits(a,-0.f)&&c==.75f);
    check(!b.prepare(fs,0));check(!b.process(p,nc,1));check(b.prepare(fs,nc));check(b.process(p,nc,1));
}
void bench(){
    using Clock=std::chrono::steady_clock;
    std::cout<<"rate,channels,block,active,repeat,ns_per_frame,budget_percent,checksum\n"<<std::setprecision(10);
    for(double fs:{48000.,96000.,192000.})for(int nc:{1,2})for(int block:{128,512})for(int active:{0,1})for(int rep=0;rep<3;++rep){
        TransientShaperBlockCore b;b.prepare(fs,nc,active?TransientSettings{8,-6}:TransientSettings{});
        std::array<float,512> l{},r{},sl{},sr{};std::mt19937 rng(43);std::uniform_real_distribution<float>d(-.8f,.8f);
        for(int j=0;j<block;++j){sl[j]=d(rng);sr[j]=d(rng);}
        float* p[]{l.data(),r.data()};double sum=0.;const int loops=524288/block;
        auto tick=[&](int i){l=sl;r=sr;if(active&&i%64==0)b.setTargets({i%128?8.:-8.,-6.});b.process(p,nc,block);sum+=l[0]+(nc==2?r[0]:0.f);};
        for(int i=0;i<200;++i)tick(i);
        const auto start=Clock::now();for(int i=0;i<loops;++i)tick(i);
        const double ns=std::chrono::duration<double,std::nano>(Clock::now()-start).count()/(loops*block);
        std::cout<<fs<<','<<nc<<','<<block<<','<<active<<','<<rep<<','<<ns<<','<<ns*fs/1.e7<<','<<sum<<'\n';
    }
}
}
int main(int argc,char** argv){
#ifdef SYNTHCAT_WRAP_ALLOC
    void* (*volatile f)(std::size_t)=std::malloc;void* (*volatile g)(std::size_t)=::operator new;
    tracking=true;allocations=0;void* a=f(8);void* b=g(8);tracking=false;std::free(a);::operator delete(b);check(allocations==2);
#endif
    for(double fs:{8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.})for(int nc:{1,2})verify(fs,nc);
    std::cerr<<checks<<" checks passed";
#ifdef SYNTHCAT_WRAP_ALLOC
    std::cerr<<"; zero tracked allocations";
#endif
    std::cerr<<'\n';if(argc==2&&std::strcmp(argv[1],"--benchmark")==0)bench();
}
