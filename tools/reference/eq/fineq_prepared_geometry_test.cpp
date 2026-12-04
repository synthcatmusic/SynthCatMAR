#include "Source/GUI/Modules/FineQPreparedGeometry.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double rate:{8000.,44100.,48000.,96000.,192000.,384000.})for(int channels:{1,2}){
    const auto g=preparedGeometry(true,rate,channels);
    ck(g.prepared&&g.rate==rate&&g.channels==unsigned(channels));
    ck(g.matches(rate,unsigned(channels)));
    ck(!g.matches(rate+1.,unsigned(channels)));
    ck(!g.matches(rate,3u-unsigned(channels)));
 }
 for(double rate:{0.,7999.,384001.,double(INFINITY),double(NAN)}){
    const auto g=preparedGeometry(true,rate,2);
    ck(!g.prepared&&g.rate==48000.&&g.channels==2&&!g.matches(48000.,2));
 }
 for(int channels:{-1,0,3,6})ck(!preparedGeometry(true,96000.,channels).prepared);
 const auto stopped=preparedGeometry(false,96000.,1);
 ck(!stopped.prepared&&stopped.rate==48000.&&stopped.channels==2);
 std::cout<<checks<<" checks passed\n";
}
