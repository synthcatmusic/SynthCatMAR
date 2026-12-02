#include "Source/DSP/Dynamics/ThreeBandCrossoverFFT.h"
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <random>
#include <new>
#include <string>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
namespace {
using Bands=ThreeBandCrossoverFFT::Bands;
unsigned long long checks=0;double worst=0.,sumError=0.;
void check(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
float clean(float x){return std::isfinite(x)?x:0.f;}
bool same(Bands a,Bands b){return a.low==b.low&&a.mid==b.mid&&a.high==b.high;}
void compare(Bands a,Bands b,double dry,double scale){
    for(auto p:{std::pair<double,double>{a.low,b.low},{a.mid,b.mid},{a.high,b.high}}){
        const double err=std::abs(p.first-p.second)/scale;worst=std::max(worst,err);check(std::isfinite(p.first)&&err<=2.e-12);
    }
    const double e=std::abs((a.low+a.mid)+a.high-dry)/scale;sumError=std::max(sumError,e);check(e<=2.e-15);
}
void verify(double fs,std::size_t part,std::array<double,2> cuts){
    ThreeBandCrossoverFFT fft,chunk,silent;ThreeBandCrossoverReference ref;
    check(fft.prepare(fs,cuts[0],cuts[1],part)&&chunk.prepare(fs,cuts[0],cuts[1],part)&&silent.prepare(fs,cuts[0],cuts[1],part)&&ref.prepare(fs,cuts[0],cuts[1]));
    const auto d=fft.latencySamples();check(d==ref.latencySamples()+part);check(!fft.prepare(fs,cuts[0],cuts[1],64)&&fft.latencySamples()==d);
    check(!fft.prepare(fs,800.,100.,part)&&fft.latencySamples()==d);
    const auto n=2*d+part*5+1033;std::vector<float> x(n);std::vector<Bands> expected(n),actual(n),blocked(n);
    std::mt19937 rng(43);std::uniform_real_distribution<float> uniform(-1.f,1.f);
    for(auto& v:x)v=uniform(rng);
    x[0]=1.f;x[1]=std::numeric_limits<float>::quiet_NaN();x[2]=std::numeric_limits<float>::infinity();x[3]=std::numeric_limits<float>::denorm_min();
    for(std::size_t i=0;i<n;++i)expected[i]=ref.process(x[i]);
#ifdef SYNTHCAT_TRACK_NEW
    allocations=0;tracking=true;
#endif
    for(std::size_t i=0;i<n;++i){actual[i]=fft.process(x[i]);check(same(silent.process(0.f),{}));}
    check(chunk.processBlock(nullptr,nullptr,0));check(!chunk.processBlock(nullptr,blocked.data(),1));check(!chunk.processBlock(x.data(),blocked.data(),2049));
    for(std::size_t i=0;i<n;){const auto k=std::min(n-i,static_cast<std::size_t>(1+rng()%2048));check(chunk.processBlock(x.data()+i,blocked.data()+i,k));i+=k;}
    fft.reset();chunk.reset();silent.reset();ref.reset();
#ifdef SYNTHCAT_TRACK_NEW
    tracking=false;check(allocations==0);
#endif
    for(std::size_t i=0;i<n;++i){check(same(actual[i],blocked[i]));compare(actual[i],i<part?Bands{}:expected[i-part],i<d?0.:clean(x[i-d]),1.);}
    for(std::size_t i=0;i<2*d+part+1;++i){const auto x0=i==0?std::numeric_limits<float>::max():0.f;const auto a=fft.process(x0),b=ref.process(x0);expected[i]=b;compare(a,i<part?Bands{}:expected[i-part],i==d?static_cast<double>(std::numeric_limits<float>::max()):0.,static_cast<double>(std::numeric_limits<float>::max()));}
}
struct Timing {double mean=0,p95=0,max=0,checksum=0;unsigned over=0;};
template<class Core> Timing measure(Core& l,Core& r,const std::vector<float>& x,const std::vector<float>& y,double fs){
    constexpr std::size_t host=128;using Clock=std::chrono::steady_clock;
    std::vector<double> times;times.reserve(x.size()/host);double sum=0.;unsigned over=0;
    for(std::size_t i=0;i<x.size();i+=host){const auto start=Clock::now();for(std::size_t j=i;j<i+host;++j){const auto a=l.process(x[j]),b=r.process(y[j]);sum+=a.low+a.mid+a.high+b.low+b.mid+b.high;}const double us=std::chrono::duration<double,std::micro>(Clock::now()-start).count();times.push_back(us);over+=us>host*1.e6/fs;}
    double total=0.;for(double t:times)total+=t;std::sort(times.begin(),times.end());return {1000.*total/x.size(),times[static_cast<std::size_t>(std::ceil(.95*times.size()))-1],times.back(),sum,over};
}
void benchmark(){
    constexpr std::size_t n=16384;std::vector<float>x(n),y(n);std::mt19937 rng(55);std::uniform_real_distribution<float> u(-.7f,.7f);for(std::size_t i=0;i<n;++i){x[i]=u(rng);y[i]=u(rng);}
    std::cout<<std::setprecision(10)<<"rate,partition,pair,direct_ns,fft_ns,ratio,direct_p95_us,fft_p95_us,direct_max_us,fft_max_us,direct_over,fft_over,fft_budget_percent\n";
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t part:{128u,256u,512u})for(int rep=0;rep<4;++rep){
        ThreeBandCrossoverReference a,b;ThreeBandCrossoverFFT c,d;check(a.prepare(fs)&&b.prepare(fs)&&c.prepare(fs,180.,2500.,part)&&d.prepare(fs,180.,2500.,part));
        // Warm both for one full record; measure repeated record in steady state.
        for(std::size_t i=0;i<n;++i){a.process(x[i]);b.process(y[i]);c.process(x[i]);d.process(y[i]);}
        Timing base,opt;auto A=[&]{base=measure(a,b,x,y,fs);};auto B=[&]{opt=measure(c,d,x,y,fs);};if(rep%2==0){A();B();}else{B();A();}
        check(std::abs(base.checksum-opt.checksum)<1.e-7);
        std::cout<<fs<<','<<part<<','<<rep<<','<<base.mean<<','<<opt.mean<<','<<opt.mean/base.mean<<','<<base.p95<<','<<opt.p95<<','<<base.max<<','<<opt.max<<','<<base.over<<','<<opt.over<<','<<opt.mean*fs/1.e7<<'\n';
    }
}
}
int main(int argc,char** argv){
    if(argc==2&&std::string(argv[1])=="--benchmark"){benchmark();return 0;}
#ifdef SYNTHCAT_TRACK_NEW
    void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
#endif
    ThreeBandCrossoverFFT empty;check(!empty.processBlock(nullptr,nullptr,0));check(same(empty.process(1.f),{}));
    const bool quick=argc==2&&std::string(argv[1])=="--quick";
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t part:{128u,256u,512u})for(auto f:{std::array<double,2>{150.,1500.},{180.,2500.},{250.,2300.},{800.,8000.}}){
        if(!quick||((fs==44100.||fs==192000.)&&(part==128||part==512)&&(f[0]==150.||f[0]==800.)))verify(fs,part,f);
    }
    std::cout<<std::setprecision(12)<<checks<<" checks passed; max normalized band error "<<worst<<"; max normalized sum error "<<sumError<<'\n';
}
