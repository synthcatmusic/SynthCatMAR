// Export actual latency-aligned engine outputs for an independent offline study.
#include "Source/DSP/Dynamics/ThreeBandRoutingCore.h"
#include <fstream>
#include <iostream>
#include <random>
#include <string>
using namespace synthcat::dynamics;
int main(int argc,char** argv){
 if(argc!=5)return 2;
 const double fs=std::stod(argv[1]),hz=std::stod(argv[2]);const int kind=std::stoi(argv[3]);
 ThreeBandRoutingCore a,b; std::array<ThreeBandSettings,3> dyn{}; ThreeBandMixSettings mix;
 for(auto& d:dyn){d.dynamics.ratio=kind>=3?4.:1.;d.dynamics.thresholdDb=-24.;}
 if(!a.prepare(fs,2,ThreeBandRoutingCore::Mode::minimumPhase,180.,2500.,256,dyn,mix)||!b.prepare(fs,2,ThreeBandRoutingCore::Mode::linearPhase,180.,2500.,256,dyn,mix))return 3;
 std::vector<ThreeBandRoutingCore::Frame> delay(b.latencySamples()+1);std::size_t pos=0;
 std::ofstream out(argv[4],std::ios::binary);if(!out)return 4;
 std::mt19937 gen(37);std::uniform_real_distribution<float> noise(-.5f,.5f);constexpr double pi=3.14159265358979323846;
 const auto n=static_cast<int>(std::llround(fs*.6));
 for(int i=0;i<n;++i){const double t=i/fs;float l=0,r=0;
  if(kind==0||kind==3){l=static_cast<float>(.45*std::sin(2*pi*hz*t));r=l;}
  else if(kind==1||kind==4){l=.6f*noise(gen);r=.65f*l+.35f*noise(gen);}
  else if(kind==2||kind==5){const double q=t-.3+double(b.latencySamples())/fs;const double env=q>=0?std::exp(-q*85.):.03;l=static_cast<float>(env*(.35*std::sin(2*pi*110*t)+.25*std::sin(2*pi*hz*t)+.15*noise(gen)));r=.8f*l;}
  else return 5;
  delay[pos]={l,r};if(++pos==delay.size())pos=0;const auto d=delay[pos];const auto x=a.process(d.left,d.right),y=b.process(l,r);const float row[]{d.left,d.right,x.left,x.right,y.left,y.right};out.write(reinterpret_cast<const char*>(row),sizeof row);
 }
 return out?0:6;
}
