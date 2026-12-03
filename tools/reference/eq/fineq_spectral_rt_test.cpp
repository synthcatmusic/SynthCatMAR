#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <new>
#include <vector>
thread_local bool inAudio=false;
thread_local unsigned long allocations=0, releases=0;
void* operator new(std::size_t n){if(inAudio)++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(inAudio&&p)++releases;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
using namespace synthcat::eq;
using Clock=std::chrono::steady_clock;
int main(){
 unsigned long long samples=0;unsigned scenarios=0;
 for(double fs:{48000.,96000.,192000.})for(unsigned fftChoice:{1u,3u})for(unsigned overlapChoice:{1u,2u})for(unsigned count:{1u,8u,24u}){
    AutomaticHostControls raw;raw.budgetChoice=2;raw.fixed.global[spectralFFT]=float(fftChoice);raw.fixed.global[spectralOverlap]=float(overlapChoice);
    // Distinct masks and timings prevent deduplication from hiding full-lane cost.
    for(unsigned i=0;i<count;++i){auto& b=raw.fixed.base.bands[i];b[enabled]=1;b[hz]=float(40.*std::pow(300.,double(i)/24.));b[q]=.7f+.1f*i;b[range]=-12;b[attack]=10+i;raw.fixed.nodeModes[i]=1;}
    auto c=std::make_unique<AutomaticEQHostController>();if(!c->prepare(fs,2,raw))return 1;
    unsigned offset=0;float l[257],r[257];float* ptr[]{l,r};
    const auto feed=[&](unsigned total,const char* stage){
       std::vector<double> timings;timings.reserve((total+256)/257);double elapsed=0.;
       for(unsigned k=0;k<total;){const unsigned n=std::min(257u,total-k);for(unsigned i=0;i<n;++i){double t=double(offset++)/fs;l[i]=float(.1*std::sin(6.283185307179586*750*t)+.07*std::sin(6.283185307179586*6000*t));r[i]=float(.1*std::cos(6.283185307179586*900*t));}
          const auto start=Clock::now();inAudio=true;const bool ok=c->processFloat(ptr,2,int(n),[](int,unsigned)noexcept{return KeyPair{};});inAudio=false;
          const double sec=std::chrono::duration<double>(Clock::now()-start).count();elapsed+=sec;timings.push_back(sec*fs/n);
          if(!ok)return false;for(unsigned i=0;i<n;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))return false;
          samples+=2*n;k+=n;
       }
       std::sort(timings.begin(),timings.end());std::cout<<int(fs)<<" Hz FFT="<<(1024u<<fftChoice)<<" overlap="<<(2u<<overlapChoice)<<" nodes="<<count<<" "<<stage<<" mean="<<100*elapsed*fs/total<<"% p99="<<100*timings[std::min(timings.size()-1,timings.size()*99/100)]<<"% max="<<100*timings.back()<<"%\n";
       return true;
    };
    inAudio=true;c->reset();inAudio=false;
    if(!feed(2*12000+unsigned(fs*.25),"steady"))return 2;
    auto next=raw;next.fixed.base.bands[0][q]=2.75f;c->observe(next);c->observe(next);
    if(c->acceptedRevision()!=2||c->requestedBank().revision!=1||c->activeBank().revision!=1)return 3;
    if(!feed(2*12000+unsigned(fs*.08)+257,"incremental"))return 4;
    auto display=std::make_unique<EQDisplaySnapshot>();
    if(!c->tryReadDisplay(*display)||display->incrementalRevision!=1||c->latencySamples()!=12000||c->activeBank().revision!=1)return 5;
    // A nonzero depth edit now splits a detector group without rebuilding.
    next.fixed.base.bands[0][range]=-11.f;c->observe(next);c->observe(next);
    if(c->acceptedRevision()!=3||c->requestedBank().revision!=1)return 6;
    if(!feed(2*12000+unsigned(fs*.08)+257,"depth"))return 7;
    if(!c->tryReadDisplay(*display)||display->incrementalRevision!=2||c->activeBank().revision!=1)return 8;
    // Crossing zero depth still rebuilds; retain the dual-bank stress gate.
    next.fixed.base.bands[0][range]=0.f;c->observe(next);c->observe(next);
    if(c->acceptedRevision()!=4||c->requestedBank().revision==c->activeBank().revision)return 9;
    if(!feed(2*12000+unsigned(fs*.08)+257,"transition"))return 10;
    if(c->activeBank().revision!=c->requestedBank().revision||c->latencySamples()!=12000)return 5;
    ++scenarios;
 }
 std::cout<<"scenarios="<<scenarios<<" samples="<<samples<<" new/new[]="<<allocations<<" delete/delete[]="<<releases<<'\n';
 return allocations||releases;
}
