#include "Source/DSP/Dynamics/ThreeBandCrossoverStaggered.h"
#include <iostream>
#include <fstream>
#include <iomanip>
#include <cstdlib>
using namespace synthcat::dynamics;
int main(int argc,char** argv){
 if(argc!=2)return 2;
 std::ofstream out(argv[1],std::ios::binary);if(!out)return 2;
 std::cout<<"fs,partition,anchor_set,blend_low,blend_high,dynamic,delay,length\n";
 const std::array<std::array<ThreeBandCrossoverStaggered::Anchor,2>,2> anchors{{{{{150.,1500.},{800.,8000.}}},{{{180.,2500.},{240.,3500.}}}}};
 const std::array<std::array<double,2>,7> blends{{{{0.,0.}},{{.25,.25}},{{.5,.5}},{{.75,.75}},{{1.,1.}},{{.25,.75}},{{0.,0.}}}};
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})for(std::size_t a=0;a<anchors.size();++a)for(std::size_t b=0;b<blends.size();++b){
  ThreeBandCrossoverStaggered e;auto t=blends[b];if(!e.prepare(fs,anchors[a][0],anchors[a][1],p,t[0],t[1]))return 1;
  const auto d=e.latencySamples(),m=d-p,n=2*m+p+2;const bool dyn=b==6;
  std::cout<<std::setprecision(12)<<fs<<','<<p<<','<<a<<','<<t[0]<<','<<t[1]<<','<<dyn<<','<<d<<','<<n<<'\n';
  for(std::size_t i=0;i<n;++i){if(dyn&&i==d-m/2&&!e.setTargets(1.,.75))return 1;
   if(dyn&&i==d&&!e.setTargets(.25,1.))return 1;
   const auto x=e.process(i==0?1.f:0.f,i==0?1.f:0.f);
   const double values[]{x.left.low,x.left.mid,x.left.high,x.right.low,x.right.mid,x.right.high};
   out.write(reinterpret_cast<const char*>(values),sizeof values);
  }
 }
 return out?0:1;
}
