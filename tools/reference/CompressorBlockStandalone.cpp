#include "Source/DSP/Dynamics/CompressorBlockCore.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <random>
#include <vector>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_WRAP_ALLOC
#include <new>
namespace { thread_local bool tracking=false; thread_local unsigned allocations=0; void note() { if(tracking) ++allocations; } }
extern "C" {
void* __real_malloc(std::size_t); void* __real_calloc(std::size_t,std::size_t); void* __real_realloc(void*,std::size_t); void* __real_aligned_alloc(std::size_t,std::size_t);
void* __wrap_malloc(std::size_t n) { note(); return __real_malloc(n); }
void* __wrap_calloc(std::size_t a,std::size_t b) { note(); return __real_calloc(a,b); }
void* __wrap_realloc(void* p,std::size_t n) { note(); return __real_realloc(p,n); }
void* __wrap_aligned_alloc(std::size_t a,std::size_t n) { note(); return __real_aligned_alloc(a,n); }
}
void* operator new(std::size_t n) { note(); if(auto* p=__real_malloc(n?n:1)) return p; throw std::bad_alloc(); }
void* operator new[](std::size_t n) { return ::operator new(n); }
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept { std::free(p); }
#endif
namespace {
unsigned long long checks=0;
void check(bool ok) { ++checks; if(!ok){ std::cerr<<"FAIL "<<checks<<'\n'; std::exit(1); } }
void run(double fs,int nc) {
    constexpr int n=16384;
    std::vector<float> l(n),r(n),refL(n),refR(n);
    std::mt19937 rng(707); std::uniform_real_distribution<float> d(-2,2);
    for(int i=0;i<n;++i) { l[i]=d(rng); r[i]=d(rng)*.3f; }
    l[5]=std::numeric_limits<float>::quiet_NaN(); r[7]=std::numeric_limits<float>::infinity();
    const CompressorSettings s{-20,4,6,10,100}, t{-32,8,2,2,400};
    const CompressorMixSettings m{2,.8,.2,DetectorMode::Peak}, z{-2,.7,.9,DetectorMode::RMS};
    CompressorBlockCore b; CompressorMixCore ref;
    check(!b.process(nullptr,nc,0)); check(!b.prepare(fs,3)); check(!b.prepare(0,nc));
    check(b.prepare(fs,nc,s,30,m)); ref.prepare(fs,s,30,m);
    check(b.latencySamples()==0); check(b.process(nullptr,nc,0));
    float sentinel=123.f; float* invalid[2]{&sentinel,&sentinel};
    check(!b.process(nullptr,nc,1)); check(!b.process(invalid,nc,-1)); check(!b.process(invalid,nc,2049));
    check(!b.process(invalid,3-nc,1)); if(nc==2) check(!b.process(invalid,nc,1));
    check(sentinel==123.f);
    for(int i=0;i<n;++i) {
        if(i==4096 || i==8192) { ref.setDynamicsTargets(i==4096?t:s); ref.setTargets(i==4096?z:m); }
        auto y=ref.process(l[i],nc==1?l[i]:r[i]);refL[i]=y.left;refR[i]=y.right;
    }
#ifdef SYNTHCAT_WRAP_ALLOC
    allocations=0; tracking=true;
#endif
    bool valid=true;
    for(int i=0;i<n;) {
        if(i==4096 || i==8192) b.setTargets(i==4096?t:s,i==4096?z:m);
        const int boundary=i<4096?4096:i<8192?8192:n;
        int size=std::min(boundary-i,1+static_cast<int>(rng()%2048));
        float* p[2]{l.data()+i,r.data()+i};valid=b.process(p,nc,size)&&valid;i+=size;
    }
    CompressorHistory::Snapshot history;
    const bool readOk=b.readHistory(history);
    b.reset();
#ifdef SYNTHCAT_WRAP_ALLOC
    tracking=false;check(allocations==0);
#endif
    check(valid);
    check(readOk);
    const auto frames=static_cast<unsigned>(std::llround(fs*.010));
    check(history.count==static_cast<unsigned>(n)/frames);
    check(history.secondsPerBin==frames/fs);
    for(unsigned i=0;i<history.count;++i) {
        float left=0.f,right=0.f;
        for(unsigned j=i*frames;j<(i+1)*frames;++j) {left=std::max(left,std::abs(refL[j]));right=std::max(right,std::abs(nc==1?refL[j]:refR[j]));}
        check(history.bins[i].output[0]==left);check(history.bins[i].output[1]==right);
    }
    check(b.readHistory(history)&&history.count==0);
    for(int i=0;i<n;++i) { check(std::isfinite(l[i])&&l[i]==refL[i]);if(nc==2) check(std::isfinite(r[i])&&r[i]==refR[i]); }
    // Detector telemetry observes the real key, not programme samples.
    check(b.prepare(fs,nc,{ -18,1,6,10,100 },30,{0,0,1,DetectorMode::Peak}));
    std::array<float,2048> programL{},programR{};programL.fill(.125f);programR.fill(.125f);
    float* program[]{programL.data(),programR.data()};
    for(int j=0;j<20;++j)check(b.processWithDetector(program,nc,2048,[](int,float,float){return std::array<double,2>{.5,.25};}));
    const auto levels=b.lastDetectorLevels();
    check(std::abs(levels.peakDb-20.*std::log10(.5))<1.e-12);
    check(std::abs(levels.rmsDb-20.*std::log10(.5))<.02);
    check(programL[0]==.125f);
    check(b.processWithDetector(program,nc,2048,[](int,float,float){return std::array<double,2>{0.,0.};}));
    check(b.lastDetectorLevels().peakDb==-240.);
    check(b.lastDetectorLevels().rmsDb<levels.rmsDb);
    b.reset();check(b.lastDetectorLevels().peakDb==-240.&&b.lastDetectorLevels().rmsDb==-240.);
    float a=-0.f,c=.75f;float* p[2]{&a,&c};check(b.process(p,nc,1));check(std::signbit(a)&&c==.75f);
}
}
int main() {
#ifdef SYNTHCAT_WRAP_ALLOC
    // Positive control: indirect calls prevent optimizer removal of allocations.
    void* (*volatile f)(std::size_t)=std::malloc; void* (*volatile g)(std::size_t)=::operator new;
    tracking=true;allocations=0;void* a=f(8);void* b=g(8);tracking=false;std::free(a);::operator delete(b);check(allocations==2);
#endif
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.}) for(int nc:{1,2}) run(fs,nc);
    std::cout<<checks<<" checks passed";
#ifdef SYNTHCAT_WRAP_ALLOC
    std::cout<<"; zero tracked allocations in tested processing/reset/target updates";
#endif
    std::cout<<'\n';
}
