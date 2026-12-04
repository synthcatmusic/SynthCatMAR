#include "Source/GUI/Modules/FineQInspectorContext.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat;
using namespace gui;
using namespace gui::fineq;
unsigned checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 for(unsigned slot=0;slot<eq::slotCount;++slot)for(unsigned sh=0;sh<10;++sh)for(unsigned phase=0;phase<3;++phase)
 for(bool spectral:{false,true})for(bool dyn:{false,true})for(bool rms:{false,true})for(bool selected:{false,true})for(bool enabled:{false,true}){
    eq::FixedHostControls c;auto& b=c.base.bands[slot];b[eq::shape]=float(sh);b[eq::enabled]=enabled;b[eq::dynamic]=dyn;b[eq::detector]=rms;c.base.phase=float(phase);c.nodeModes[slot]=spectral;
    const auto original=c;const auto rows=contextualInspectorRows(c,slot,selected);
    ck(c.base==original.base&&c.spectral==original.spectral&&c.global==original.global&&c.nodeModes==original.nodeModes,"read only");
    if(!selected){ck(rows.none(),"no selection");continue;}
    ck(rows[eq::placement]==!spectral,"routing");ck(rows[eq::shelf]==(sh==1||sh==2||sh==7),"shelf S");
    ck(rows[eq::order]==(!spectral&&(sh==3||sh==4||sh==5||sh==6||sh==9)),"order");
    const bool ordinary=!spectral&&dyn&&sh<=2&&phase!=2;
    ck(rows[eq::dynamic]==(!spectral&&(dyn||(sh<=2&&phase!=2))),"mode recovery");
    for(unsigned f:{eq::source,eq::ratio,eq::attack,eq::release,eq::range})ck(rows[f]==(spectral||ordinary),"common dynamic controls");
    for(unsigned f:{eq::detector,eq::threshold,eq::knee,eq::autoThreshold,eq::autoTiming})ck(rows[f]==ordinary,"conventional detector only");
    ck(rows[eq::rms]==(ordinary&&rms),"RMS context");
    for(unsigned f:{eq::enabled,eq::shape,eq::hz,eq::gain,eq::q})ck(!rows[f],"island controls not duplicated");
    if(spectral)for(unsigned f=0;f<eq::fieldCount;++f)if(rows[f])ck(spectralInspectorEditable(f),"spectral supported field");
 }
 eq::FixedHostControls c;ck(contextualInspectorRows(c,eq::slotCount,true).none(),"invalid slot");
 c.base.bands[0][eq::shape]=std::numeric_limits<float>::quiet_NaN();ck(contextualInspectorRows(c,0,true).none(),"invalid shape");
 c.base.bands[0][eq::shape]=.5f;ck(contextualInspectorRows(c,0,true).none(),"fractional shape");
 std::cout<<checks<<" checks passed\n";
}
