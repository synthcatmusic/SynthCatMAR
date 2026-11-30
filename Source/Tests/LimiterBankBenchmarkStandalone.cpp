#include "../DSP/Limiter/GuardedLimiterEngine.h"
#include <chrono>
#include <iostream>
#include <vector>
#include <iomanip>
using namespace synthcat::dsp;
using Clock=std::chrono::steady_clock;
int main(){
 auto e=std::make_unique<GuardedLimiterEngine>();
 constexpr unsigned N=8192;std::array<std::array<float,2>,N> x{};unsigned seed=17;for(auto& v:x)for(auto& s:v){seed=1664525u*seed+1013904223u;s=(static_cast<float>(seed>>16)/32768.f-1.f)*1.5f;}
 volatile double sink=0.;std::cout<<"rate,channels,callback,variable,mean_budget_pct,max_budget_pct,over\n";
 for(double sr:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u})for(unsigned block:{64u,256u,1024u})for(bool var:{false,true}){
  GuardedLimiterEngine::Config c;c.limiter.sampleRate=sr;c.limiter.channels=ch;c.limiter.lookahead=unsigned(std::llround(sr*.005));c.limiter.variableLookahead=var;
  if(!e->prepare(c))return 2;
  for(auto v:x)sink+=e->process(v[0],v[1]).audio[0];
  double total=0,max=0;unsigned over=0;
  for(unsigned j=0;j<N;j+=block){const auto t=Clock::now();for(unsigned i=j;i<j+block;++i)sink+=e->process(x[i][0],x[i][1],1.,0.f,5.).audio[0];double p=100.*sr/block*std::chrono::duration<double>(Clock::now()-t).count();total+=p;max=std::max(max,p);if(p>100.)++over;}
  std::cout<<sr<<','<<ch<<','<<block<<','<<var<<','<<total/(N/block)<<','<<max<<','<<over<<'\n';
 }
 return std::isfinite(sink)?0:1;
}
