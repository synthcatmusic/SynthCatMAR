// Independent Phase 8.0c1 selector audit. No JUCE required.
// From repository root:
// g++ -std=c++17 -O2 -Wall -Wextra -ISource tools/reference/sidechain/CompressorDetectorSourceAudit.cpp -o /tmp/smt-detector-audit && /tmp/smt-detector-audit
// Repeat with -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer.
// Executed against exact 74a12f0 blobs 1c4ab7e180fb1a5db2094495bb969be08eba2193
// (selector) and 3ccf60cdc8678b6b77a13d5859a4f5fbbdbabda0 (history header).
// Both local runs passed 6,400,048 checks. Not a native host/PDC or full JUCE test.
#include "DSP/Dynamics/CompressorDetectorSource.h"
#include <cassert>
#include <iostream>
#include <random>
#include <limits>
using namespace synthcat;
using S=dsp::SidechainHistory::Sample;
long checks=0;
void check(bool x){++checks;if(!x){std::cerr<<"failure "<<checks<<'\n';std::abort();}}
double mag(float x){return std::isfinite(x)?std::min(std::abs(double(x)),1e6):0.;}
int main(){
 std::mt19937 rng(87319); std::uniform_real_distribution<float> sig(-2,2);
 for(double fs:{8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.})for(int nc:{1,2}){
  dynamics::CompressorDetectorSource d;d.prepare(fs,0); int N=std::lround(fs*.02),target=0,age=N;std::array<long double,3> w{1,0,0},start=w;
  for(int i=0;i<100000;++i){
   if(i%199==0||i==50000){int t=i==50000?0:rng()%4;t=t<3?t:0;d.setTarget(t);if(t!=target){start=w;target=t;age=0;}}
   if(age<N){++age;long double a=(long double)age/N;for(int j=0;j<3;++j)w[j]=start[j]*(1-a)+(j==target?a:0);}
   float l=sig(rng),r=nc==1?l:sig(rng);if(i%173==0)l=std::numeric_limits<float>::quiet_NaN();
   S p{sig(rng),sig(rng),static_cast<unsigned>(rng()%3)},e{sig(rng),sig(rng),static_cast<unsigned>(rng()%3)};if(p.channels==1)p.right=p.left;if(e.channels==1)e.right=e.left;if(i%71==0)e={0,0,2};
   auto key=[&](S x){if(!x.channels)return std::array<double,2>{mag(l),mag(r)};double a=mag(x.left),b=mag(x.right);if(nc==1)a=b=std::max(a,b);return std::array<double,2>{a,b};};
   int pr=0,er=0;auto actual=d.next(l,r,nc,[&]{++pr;return p;},[&]{++er;return e;});auto pk=key(p),ek=key(e);
   for(int c=0;c<2;++c){double expected=w[0]*mag(c?r:l)+w[1]*pk[c]+w[2]*ek[c];check(std::abs((std::isfinite(actual[c])?std::min(std::abs(actual[c]),1e6):0.)-expected)<5e-7);}
   check(pr==(w[1]>0));check(er==(w[2]>0));
  }
  d.reset(0);int calls=0;auto a=d.next(-.5f,.75f,nc,[&]{++calls;return S{};},[&]{++calls;return S{};});check(a[0]==-.5&&a[1]==.75&&calls==0);
  d.setTarget(2);for(int i=0;i<N;++i)d.next(.5f,.5f,nc,[]{return S{};},[]{return S{0,0,2};});a=d.next(.5f,.5f,nc,[]{return S{};},[]{return S{0,0,2};});check(a[0]==0&&a[1]==0);a=d.next(.5f,.5f,nc,[]{return S{};},[]{return S{};});check(a[0]==.5&&a[1]==.5);
 }
 std::cout<<checks<<" checks passed\n";
}
