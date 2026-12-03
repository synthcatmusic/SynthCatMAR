#include "Source/GUI/Modules/FineQCurveGeometry.h"
#include "Source/GUI/Modules/EQGraphModel.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat::gui;
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}}
template<std::size_t N> void verify(const std::array<float,N>& data,const Viewport& view){
    const auto result=visibleCurve(data,view);ck(result.valid&&result.count>=2&&result.count<=2*N+2);ck(result.points[0].x==0.&&result.points[result.count-1].x==1.);
    for(std::size_t i=0;i<result.count;++i){const auto p=result.points[i];const double x=view.toFull(p.x)*(N-1);const auto j=std::min(N-2,static_cast<std::size_t>(x));const double ref=double(data[j])+(x-j)*(double(data[j+1])-data[j]);ck(std::abs(p.db-ref)<1.e-9);ck(p.x>=0.&&p.x<=1.);if(i){const auto a=result.points[i-1];ck(p.x>=a.x);ck(!(p.db*a.db<0.));}}
}
int main(){
    for(unsigned pattern=0;pattern<8;++pattern){std::array<float,321> a{};for(unsigned i=0;i<a.size();++i)a[i]=pattern==0?0.f:pattern==1?float(i%2?30:-30):pattern==2?float(i%3==0?0:i%3==1?5:-5):float(40.*std::sin(i*.1*pattern));
        Viewport v;verify(a,v);ck(visibleCurve(a,v).nonzero==(pattern!=0));for(double anchor:{0.,.1,.33,.5,.9,1.})for(double factor:{1.25,2.,4.,8.}){v.reset();ck(v.zoom(anchor,factor));verify(a,v);ck(v.pan(.13));verify(a,v);}}
    std::array<float,3> invalid{0.f,std::numeric_limits<float>::quiet_NaN(),1.f};ck(!visibleCurve(invalid,Viewport{}).valid);
    for(double fs:{44100.,48000.,96000.,192000.})for(auto mode:{synthcat::eq::HostEQMode::minimum,synthcat::eq::HostEQMode::analogExperimental,synthcat::eq::HostEQMode::linear}){
        EQGraphRequest r;r.rate=fs;r.config.mode=mode;r.config.resolution=synthcat::eq::LinearResolution::low;
        auto& b=r.config.eq.audio.slots[0];b.enabled=true;b.hz=1200.;b.gainDb=-8.;b.q=1.5;
        auto& c=r.config.eq.audio.slots[1];c.enabled=true;c.hz=6000.;c.gainDb=5.;c.shape=synthcat::eq::SlotShape::highShelf;
        const auto g=buildEQGraph(r);ck(g.valid);Viewport v;verify(g.bands[0],v);verify(g.bands[1],v);ck(v.zoom(.65,4.));verify(g.bands[0],v);verify(g.bands[1],v);
    }
    std::cout<<checks<<" checks passed\n";
}
