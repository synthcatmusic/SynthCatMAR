#include "Source/GUI/Modules/EQGraphModel.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat;
unsigned checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 using namespace gui;using namespace eq;
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(auto sh:{SlotShape::bell,SlotShape::lowShelf,SlotShape::highShelf})for(double base:{-22.,0.,22.})for(double delta:{-18.,0.,18.}){
    SlotSettings s;s.enabled=true;s.shape=sh;s.hz=1200.;s.q=1.5;s.shelfSlope=.7;s.gainDb=base;
    std::array<float,321> a{};ck(dynamicResponse(s,fs,base+delta,a),"design");
    DynamicGainFilter filter;ck(filter.prepare(fs,1,s),"SVF prepare");
    const EQGraphScale scale(fs);constexpr unsigned n=8192;
    std::array<double,n> impulse{};for(unsigned i=0;i<n;++i)impulse[i]=filter.process({i==0?1.:0.,0.},delta).left;
    ck(filter.appliedGainDb()==std::clamp(base+delta,-30.,30.),"physical cap");
    for(unsigned i:{0u,37u,80u,140u,180u,240u,320u}){const auto hz=scale.frequency(double(i)/320.);const auto z=std::polar(1.,-6.283185307179586*hz/fs);std::complex<double> power=1.,h=0.;for(double v:impulse){h+=v*power;power*=z;}ck(std::abs(a[i]-20.*std::log10(std::abs(h)))<2.e-4,"independent SVF impulse");}
    for(auto mode:{HostEQMode::minimum,HostEQMode::analogExperimental}){
        EQGraphRequest req;req.rate=fs;req.config.mode=mode;req.config.eq.audio.slots[0]=s;req.config.eq.dynamics[0].enabled=true;req.config.eq.dynamics[0].detector.rangeDb=delta;
        const auto g=buildEQGraph(req);ck(g.valid&&g.dynamic[0]&&!g.dynamic[1],"dynamic metadata");ck(g.dynamicEndpoint[0]==a,"endpoint");std::array<float,321> neutral{};ck(dynamicResponse(s,fs,base,neutral),"base");for(unsigned i=0;i<321;++i)ck(std::abs(g.bands[0][i]-neutral[i])<1.e-5,"base preserved");
    }
 }
 FixedHostControls a,b;a.base.bands[0][enabled]=1;a.base.bands[0][dynamic]=1;b=a;b.base.bands[0][range]=-12;
 ck(sameStationaryGraph(a,b)&&!sameRequestedGraph(a,b),"range invalidation");b=a;b.base.bands[0][threshold]=-40;ck(sameRequestedGraph(a,b),"detector does not change endpoints");a.base.bands[0][dynamic]=b.base.bands[0][dynamic]=0;b.base.bands[0][range]=-12;ck(sameRequestedGraph(a,b),"inactive range");
 SlotSettings s;s.enabled=true;std::array<float,321> out{};out.fill(42.f);const auto prior=out;ck(!dynamicResponse(s,48000.,std::numeric_limits<double>::quiet_NaN(),out)&&out==prior,"invalid atomic output");s.shape=SlotShape::notch;ck(!dynamicResponse(s,48000.,5.,out)&&out==prior,"unsupported shape");
 std::cout<<checks<<" checks passed\n";
}
