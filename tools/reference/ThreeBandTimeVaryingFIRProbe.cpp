#include "Source/DSP/Dynamics/ThreeBandTimeVaryingFIR.h"
#include <iostream>
#include <iomanip>
#include <random>
using namespace synthcat::dynamics;
int main(){
 std::cout<<"fs,spacing,i,l,r,lo,hi,ll,lm,lh,rl,rm,rh\n"<<std::setprecision(17);
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned spacing:{5u,10u}){
 ThreeBandTimeVaryingFIR e;if(!e.prepare(fs,150,1500,spacing))return 1;auto m=e.latencySamples();std::mt19937 rng(53);std::uniform_real_distribution<float> u(-.9f,.9f);
 for(std::size_t i=0;i<3*m+17;++i){if(i==m)e.setTargets(800,8000);if(i==m+m/2)e.setTargets(437.125,6342.625);float l=u(rng),r=u(rng);if(i==0){l=1;r=-1;}auto y=e.process(l,r);auto q=e.currentCutoffs();std::cout<<fs<<','<<spacing<<','<<i<<','<<l<<','<<r<<','<<q.low<<','<<q.high<<','<<y.left.low<<','<<y.left.mid<<','<<y.left.high<<','<<y.right.low<<','<<y.right.mid<<','<<y.right.high<<'\n';}
 }
}
