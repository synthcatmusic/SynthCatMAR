#include "Source/State/ParameterTimeline.h"
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <new>
using namespace synthcat::state;
static std::atomic<unsigned> allocations{0};
static bool track=false;
#if defined(_MSC_VER)
#define MAR_NOINLINE __declspec(noinline)
#else
#define MAR_NOINLINE __attribute__((noinline))
#endif
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
MAR_NOINLINE void operator delete(void* p)noexcept{std::free(p);}
MAR_NOINLINE void operator delete[](void* p)noexcept{std::free(p);}
MAR_NOINLINE void operator delete(void* p,std::size_t)noexcept{std::free(p);}
MAR_NOINLINE void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 using R=ParameterHistoryResult;using S=ParameterTimeline<3>::Snapshot;
 ParameterTimeline<3> h;h.initialise(926);
 S live(926,0.f),next=live,stale=live;stale[42]=99.f;
 auto apply=[&](const S& target,const S& expected){ck(live==expected);std::copy(target.begin(),target.end(),live.begin());return true;};
 auto reject=[](const S&,const S&){return false;};
 track=true;
 ck(h.replay(false,live,apply)==R::empty);
 for(int i=1;i<=100;++i){next[0]=float(i);ck(h.record(live,next));std::copy(next.begin(),next.end(),live.begin());ck(h.size()==std::size_t(std::min(i,3)));}
 ck(h.replay(false,live,reject)==R::rejected&&live[0]==100.f);
 for(int i=99;i>=97;--i){ck(h.replay(false,live,apply)==R::applied);ck(live[0]==float(i));}
 ck(!h.canUndo()&&h.canRedo());ck(!h.record(live,live)&&h.canRedo());
 ck(h.replay(true,live,apply)==R::applied&&live[0]==98.f);
 std::copy(live.begin(),live.end(),next.begin());next[1]=7.f;
 ck(h.record(live,next));std::copy(next.begin(),next.end(),live.begin());ck(!h.canRedo());
 ck(h.replay(false,live,apply)==R::applied&&live[1]==0.f);
 ck(h.replay(true,stale,apply)==R::stale&&!h.canUndo()&&!h.canRedo());
 track=false;ck(allocations.load()==0);std::cout<<checks<<" checks passed; no new/new[] calls in record/replay\n";
}
