#include "Source/DSP/EQ/AutomaticEQBridge.h"
#include "Source/DSP/EQ/EQProgrammeCapture.h"
#include <cstdlib>
#include <iostream>
thread_local bool audio=false;thread_local unsigned long allocs=0,frees=0;
void* operator new(std::size_t n){if(audio)++allocs;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(audio&&p)++frees;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
int main(){using namespace synthcat::eq;using E=AutomaticEQBridge;using S=E::Submit;E e;FixedEQConfiguration a,b,c;for(unsigned i=0;i<24;++i){auto& x=a.eq.audio.slots[i];x.enabled=true;x.hz=200.+300.*i;x.gainDb=.5;}
 b=a;for(unsigned i=0;i<24;++i){b.eq.dynamics[i].enabled=true;b.eq.dynamics[i].detector.hz=b.eq.audio.slots[i].hz;b.eq.dynamics[i].detector.rangeDb=-3.;}c=a;c.mode=HostEQMode::linear;c.resolution=LinearResolution::high;c.spectralEnabled=true;c.fft=2048;for(unsigned i=0;i<24;++i){c.spectral[i].enabled=true;c.spectral[i].source=KeySource::external;}
 EQProgrammeCapture capture;if(!e.prepare(48000,2,12000,a)||!capture.prepare(48000,2,12000))return 1;
 float l[2048]{},r[2048]{};float* p[]{l,r};
 for(int i=0;i<100;++i){if(i==1){a.eq.audio.slots[0].gainDb=-4.;if(e.submit(a)!=S::staticIncremental)return 2;}if(i==5&&e.submit(b)!=S::structural)return 3;if(i==7){b.eq.dynamics[0].detector.thresholdDb=-40.;if(e.submit(b)!=S::hybridIncremental)return 4;}if(i==35&&e.submit(c)!=S::structural)return 5;if(i==70&&e.submit(a)!=S::structural)return 6;
  audio=true;if(i==10){e.reset();capture.reset();}if(!capture.before(p,2,2048))return 8;if(!e.processFloat(p,2,2048,[](int,unsigned) noexcept{return KeyPair{{},{.1,0.,1}};}))return 7;if(!capture.after(p,2,2048))return 9;audio=false;EQProgrammeFrame frame;capture.read(frame);}
 std::cout<<"new/new[]="<<allocs<<" delete/delete[]="<<frees<<" frames=204800 structural revision="<<e.activeBank().revision<<'\n';return allocs||frees||e.activeBank().revision!=4;}
