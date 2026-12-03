#include "Source/DSP/EQ/HostHybridBridge.h"
#include <cstdlib>
#include <iostream>
thread_local bool audio=false;
thread_local unsigned long allocs=0, frees=0;
void* operator new(std::size_t n){if(audio)++allocs;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept{if(audio&&p)++frees;std::free(p);}
void operator delete[](void* p) noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept{::operator delete(p);}
int main(){using namespace synthcat::eq;HostHybridBridge bridge;AdaptiveHybridConfiguration a,b;b.audio.slots[0].enabled=true;b.audio.slots[0].gainDb=-9;
 if(!bridge.prepare(48000,2,a)||bridge.submit(b,PhaseMode::analogExperimental)!=HostHybridBridge::Submit::accepted)return 1;
 float l[2048]{},r[2048]{};float* p[]{l,r};
 audio=true;
 for(int i=0;i<100;++i){if(i==1)bridge.reset();if(!bridge.processFloat(p,2,2048,[](int){return KeyPair{};}))return 2;}
 audio=false;
 std::cout<<"new/new[]="<<allocs<<" delete/delete[]="<<frees<<" frames=204800 applied="<<bridge.appliedRevision()<<'\n';
 return allocs||frees||bridge.appliedRevision()!=2;
}
