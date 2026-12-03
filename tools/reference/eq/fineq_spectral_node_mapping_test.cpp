#include "Source/DSP/EQ/SpectralNodeMapping.h"
#include "Source/DSP/EQ/LiveFixedLatencyEQBridge.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using namespace synthcat::eq;
int main(){unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u})for(bool legacyOn:{false,true})for(unsigned count=0;count<=slotCount;++count){
    FixedHostControls raw;SpectralNodeModes modes{};raw.global[spectralEnabled]=legacyOn?1.f:0.f;
    for(unsigned i=0;i<count;++i)raw.spectral[i][spEnabled]=1;
    for(unsigned i=0;i<slotCount;++i){auto& b=raw.base.bands[i];b[enabled]=1;b[shape]=float(i%3);b[hz]=100.f+100.f*float(i);b[range]=-9;b[source]=float(i%3);}
    SpectralNodePlan plan;ck(compileSpectralNodes(raw,modes,fs,ch,plan)==SpectralNodeResult::ok);ck(plan.config.spectralEnabled==legacyOn);
    for(unsigned i=0;i<slotCount;++i)ck(plan.nodeLane[i]==noSpectralLane&&plan.legacyLane[i]==(i<count?i:noSpectralLane));
    for(unsigned i=0;i<slotCount-count;++i){modes[i]=1;ck(compileSpectralNodes(raw,modes,fs,ch,plan)==SpectralNodeResult::ok);ck(plan.nodeLane[i]==count+i);const auto& b=plan.config.spectral[count+i];ck(b.enabled&&b.envelope.hz==raw.base.bands[i][hz]&&b.dynamics.maxCutDb==9&&unsigned(b.envelope.shape)==1+i%3&&unsigned(b.source)==i%3);for(unsigned j=0;j<count;++j)ck(plan.config.spectral[j].enabled==legacyOn&&plan.legacyLane[j]==j);unsigned delay=0;ck(LiveFixedLatencyEQBridge::requiredLatency(plan.config,delay)&&delay==2560);}
    if(count){auto before=plan;modes[slotCount-count]=1;ck(compileSpectralNodes(raw,modes,fs,ch,plan)==SpectralNodeResult::capacity);ck(plan.nodeLane==before.nodeLane&&plan.legacyLane==before.legacyLane&&plan.config.spectralEnabled==before.config.spectralEnabled);}
 }
 FixedHostControls raw;SpectralNodeModes modes{};modes[0]=1;auto& b=raw.base.bands[0];b[enabled]=1;SpectralNodePlan plan;
 for(unsigned f:{shape,placement,dynamic,range,autoThreshold,autoTiming}){const auto old=b[f];b[f]=f==shape?3.f:1.f;ck(compileSpectralNodes(raw,modes,48000,2,plan)==SpectralNodeResult::unsupported);b[f]=old;}
 modes[0]=std::numeric_limits<float>::quiet_NaN();ck(compileSpectralNodes(raw,modes,48000,2,plan)==SpectralNodeResult::invalid);modes[0]=1;
 // Actual staged bridge audio: neutral static Bell plus spectral attenuation.
 b[hz]=750;b[q]=2;b[range]=-18;b[attack]=.01f;b[release]=1;
 ck(compileSpectralNodes(raw,modes,48000,2,plan)==SpectralNodeResult::ok);FixedLatencyEQBridge bridge;ck(bridge.prepare(48000,2,plan.config));ck(bridge.latencySamples()==2560);
 constexpr unsigned n=65536;std::vector<float> l(n),r(n);for(unsigned i=0;i<n;++i)l[i]=r[i]=float(.3*std::sin(2*3.141592653589793*750*i/48000)+.3*std::sin(2*3.141592653589793*6000*i/48000));float* ptr[]={l.data(),r.data()};ck(bridge.process(ptr,2,n));ck(l==r);
 auto amp=[&](double f){double x=0,y=0;for(unsigned i=n-16384;i<n;++i){double a=2*3.141592653589793*f*i/48000;x+=l[i]*std::cos(a);y+=l[i]*std::sin(a);}return 2*std::hypot(x,y)/16384;};
 const auto centre=amp(750),outside=amp(6000);std::cout<<"centre "<<centre<<" outside "<<outside<<'\n';ck(centre<.25&&outside>.28&&outside<.32);ck(bridge.spectralEngine()->telemetry().peak(plan.nodeLane[0])>0.);
 std::cout<<checks<<" checks passed\n";
}
