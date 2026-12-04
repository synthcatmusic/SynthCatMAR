#pragma once
#include "../DSP/EQ/AutomaticEQHostControls.h"
#include <vector>
#include <string_view>
namespace synthcat::eq::factory {
struct Preset { std::string_view category, name; AutomaticHostControls controls; bool stereoOnly=false; };
inline void put(AutomaticHostControls& c,unsigned i,SlotShape s,Placement p,float f,float g,float qq,float o,float d,float th,float r,float a,float rel) noexcept {
 auto& b=c.fixed.base.bands[i]; b[enabled]=1; b[shape]=static_cast<float>(s); b[placement]=static_cast<float>(p); b[hz]=f; b[gain]=g; b[q]=qq; b[order]=o; b[dynamic]=d!=0; b[range]=d; b[threshold]=th; b[ratio]=r; b[attack]=a; b[release]=rel; }
inline void spectral(AutomaticHostControls& c,unsigned i,float lo,float hi,float cut,float prom) noexcept { auto& b=c.fixed.spectral[i]; c.fixed.global[spectralEnabled]=1; b[spEnabled]=1;b[spLow]=lo;b[spHigh]=hi;b[spCut]=cut;b[spProminence]=prom; }
// Legacy hard regions are retained for recipes requiring unlinked stereo.
// A spectral Bell has half-depth at +/-1/(2Q) octaves. Match the old
// interval's geometric centre and half-depth endpoints, not its hard mask.
inline void spectralNode(AutomaticHostControls& c,unsigned i,float lo,float hi,float cut,KeySource key=KeySource::internal) noexcept {
 auto& b=c.fixed.base.bands[i];
 b[enabled]=1.f;b[shape]=static_cast<float>(SlotShape::bell);b[placement]=static_cast<float>(Placement::stereo);
 b[hz]=static_cast<float>(std::sqrt(double(lo)*hi));b[q]=static_cast<float>(std::clamp(1./std::log2(double(hi)/lo),.1,30.));
 b[gain]=0.f;b[dynamic]=0.f;b[range]=-cut;b[source]=static_cast<float>(key);
 b[ratio]=spFields[spRatio].initial;b[attack]=spFields[spAttack].initial;b[release]=spFields[spRelease].initial;
 c.fixed.nodeModes[i]=1.f;
}
// Adaptive policy is explicit per dynamic band; fixed thresholds remain available.
inline void adapt(AutomaticHostControls& c,unsigned i,bool thresholdAuto,bool timingAuto,bool rmsDetector) noexcept {
 auto& b=c.fixed.base.bands[i];b[autoThreshold]=thresholdAuto?1.f:0.f;b[autoTiming]=timingAuto?1.f:0.f;b[detector]=rmsDetector?1.f:0.f;
}
inline constexpr std::size_t factoryPresetCount=212;
// Allocate the catalogue on the heap: 212 complete control snapshots can exceed
// the available Windows message-thread stack when opening an editor.
// This is non-real-time initialization; allocation failure must not terminate via noexcept.
inline std::vector<Preset> makeBank() { std::vector<Preset> result(factoryPresetCount);
{ auto& p=result[0]; p.category="Utility"; p.name="Neutral"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
}
{ auto& p=result[1]; p.category="Utility"; p.name="Subsonic cleanup"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,22.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[2]; p.category="Utility"; p.name="Gentle low pass"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highCut,Placement::stereo,15000.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[3]; p.category="Utility"; p.name="Band-limited monitor"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,320.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,3400.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[4]; p.category="Utility"; p.name="Narrow band audition"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bandPass,Placement::stereo,1000.0f,0.0f,2.5f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[5]; p.category="Utility"; p.name="Mains hum 50 Hz"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::notch,Placement::stereo,50.0f,0.0f,12.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::notch,Placement::stereo,100.0f,0.0f,15.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::notch,Placement::stereo,150.0f,0.0f,18.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[6]; p.category="Utility"; p.name="Mains hum 60 Hz"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::notch,Placement::stereo,60.0f,0.0f,12.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::notch,Placement::stereo,120.0f,0.0f,15.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::notch,Placement::stereo,180.0f,0.0f,18.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[7]; p.category="Utility"; p.name="Warm tilt"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::tiltShelf,Placement::stereo,1000.0f,-2.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[8]; p.category="Utility"; p.name="Bright tilt"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::tiltShelf,Placement::stereo,1000.0f,2.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[9]; p.category="Utility"; p.name="Steep rumble filter"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,28.0f,0.0f,0.707f,8.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[10]; p.category="Templates"; p.name="Five neutral nodes"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,75.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,250.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1000.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,3,SlotShape::bell,Placement::stereo,3500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,4,SlotShape::bell,Placement::stereo,12000.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[11]; p.category="Templates"; p.name="Seven neutral nodes"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,45.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,125.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,350.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,3,SlotShape::bell,Placement::stereo,1000.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,4,SlotShape::bell,Placement::stereo,2500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,5,SlotShape::bell,Placement::stereo,6500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,6,SlotShape::bell,Placement::stereo,15000.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[12]; p.category="Mastering"; p.name="Air and depth"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,65.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,310.0f,-0.7f,0.85f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,11500.0f,1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[13]; p.category="Mastering"; p.name="Low mid clearance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,220.0f,-1.2f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,470.0f,-0.5f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[14]; p.category="Mastering"; p.name="Balanced smile"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,80.0f,0.9f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,900.0f,-0.6f,0.6f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,10000.0f,0.9f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[15]; p.category="Mastering"; p.name="Soft top end"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,6500.0f,-1.2f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2800.0f,-0.6f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[16]; p.category="Mastering"; p.name="Presence without glare"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,1500.0f,0.6f,0.7f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,3500.0f,0.0f,1.4f,2.0f,-1.8f,-20.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[17]; p.category="Mastering"; p.name="Controlled low end"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,25.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,80.0f,0.0f,0.7f,2.0f,-2.0f,-18.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[18]; p.category="Mastering"; p.name="Stereo bass focus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::lowCut,Placement::side,110.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[19]; p.category="Mastering"; p.name="Side air"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::highShelf,Placement::side,10500.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[20]; p.category="Mastering"; p.name="Midrange breathing room"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::mid,420.0f,-1.2f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::side,8000.0f,0.6f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[21]; p.category="Mastering"; p.name="Linear gentle polish"; p.controls.fixed.base.phase=2.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,120.0f,-0.6f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,9500.0f,0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[22]; p.category="Mastering"; p.name="Spectral restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,10000.0f,0.4f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
spectralNode(p.controls,1,2200.0f,6500.0f,1.5f);
}
{ auto& p=result[23]; p.category="Mastering"; p.name="Analog broad balance"; p.controls.fixed.base.phase=1.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,100.0f,0.6f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,550.0f,-0.6f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,8500.0f,0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[24]; p.category="Mix Bus"; p.name="Subgroup definition"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,300.0f,-1.8f,0.85f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,0.9f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[25]; p.category="Mix Bus"; p.name="Bus edge control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,3200.0f,0.0f,1.1f,2.0f,-3.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[26]; p.category="Mix Bus"; p.name="Low mid adaptive control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,190.0f,0.0f,0.9f,2.0f,-3.0f,-23.0f,3.0f,12.0f,120.0f);
adapt(p.controls,0,true,false,true);
}
{ auto& p=result[27]; p.category="Mix Bus"; p.name="Wide upper ambience"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::highShelf,Placement::side,7500.0f,1.2f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::side,300.0f,-0.7f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[28]; p.category="Mix Bus"; p.name="Smooth spectral bus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,1800.0f,8000.0f,2.5f);
}
{ auto& p=result[29]; p.category="Drums"; p.name="Kick weight"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,55.0f,2.5f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,280.0f,-3.0f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,3200.0f,1.5f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[30]; p.category="Drums"; p.name="Kick transient"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,80.0f,1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,420.0f,-2.0f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,4200.0f,2.5f,1.4f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[31]; p.category="Drums"; p.name="Kick resonant boom"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,95.0f,0.0f,2.0f,2.0f,-5.0f,-20.0f,3.0f,8.0f,140.0f);
}
{ auto& p=result[32]; p.category="Drums"; p.name="Snare body"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,180.0f,2.0f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,650.0f,-2.0f,1.4f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,4500.0f,1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[33]; p.category="Drums"; p.name="Snare ring control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,850.0f,0.0f,5.0f,2.0f,-6.0f,-26.0f,3.0f,5.0f,130.0f);
}
{ auto& p=result[34]; p.category="Drums"; p.name="Snare wire detail"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,180.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,7000.0f,2.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[35]; p.category="Drums"; p.name="Floor tom weight"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,32.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,80.0f,2.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,420.0f,-3.0f,1.3f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[36]; p.category="Drums"; p.name="Rack tom definition"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,55.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,140.0f,2.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,520.0f,-2.5f,1.4f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[37]; p.category="Drums"; p.name="Overhead clearance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,160.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,500.0f,-1.6f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[38]; p.category="Drums"; p.name="Cymbal softener"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,8000.0f,-1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
spectralNode(p.controls,1,5500.0f,14000.0f,4.0f);
}
{ auto& p=result[39]; p.category="Drums"; p.name="Hi hat clarity"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,380.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,10000.0f,1.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[40]; p.category="Drums"; p.name="Room control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,250.0f,0.0f,0.9f,2.0f,-4.0f,-22.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,7000.0f,-1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[41]; p.category="Drums"; p.name="Electronic clap focus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,180.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,2.0f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,9500.0f,-1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[42]; p.category="Drums"; p.name="Drum bus punch"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,80.0f,1.5f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,320.0f,-1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,4500.0f,1.2f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[43]; p.category="Bass"; p.name="Bass DI clarity"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,32.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,250.0f,-2.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1100.0f,2.0f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[44]; p.category="Bass"; p.name="Bass note balance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,110.0f,0.0f,0.9f,2.0f,-4.0f,-22.0f,3.0f,20.0f,180.0f);
}
{ auto& p=result[45]; p.category="Bass"; p.name="Synth bass sub focus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,28.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::lowShelf,Placement::stereo,75.0f,1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,900.0f,-1.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[46]; p.category="Bass"; p.name="Bass upper detail"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,600.0f,1.2f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,2.0f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[47]; p.category="Bass"; p.name="Bass mid layer"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,110.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,2.0f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highCut,Placement::stereo,6500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[48]; p.category="Guitar"; p.name="Acoustic body cleanup"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,75.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,230.0f,-2.5f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,8000.0f,1.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[49]; p.category="Guitar"; p.name="Acoustic string control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,3400.0f,0.0f,1.5f,2.0f,-4.0f,-25.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[50]; p.category="Guitar"; p.name="Electric mix fit"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,85.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,1.7f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highCut,Placement::stereo,8500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[51]; p.category="Guitar"; p.name="Distortion edge smoothing"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,2300.0f,8000.0f,4.0f);
}
{ auto& p=result[52]; p.category="Guitar"; p.name="Nylon warmth"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,110.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,250.0f,1.0f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,5600.0f,-1.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[53]; p.category="Vocals"; p.name="Lead foundation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,75.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,240.0f,-2.0f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,3500.0f,1.5f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,3,SlotShape::highShelf,Placement::stereo,11500.0f,1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[54]; p.category="Vocals"; p.name="Sibilance restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,6500.0f,0.0f,2.2f,2.0f,-5.0f,-28.0f,3.0f,2.0f,80.0f);
}
{ auto& p=result[55]; p.category="Vocals"; p.name="Spectral sibilance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,4800.0f,11500.0f,5.0f);
}
{ auto& p=result[56]; p.category="Vocals"; p.name="Nasal correction"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,1050.0f,-2.5f,2.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,3000.0f,0.0f,1.2f,2.0f,-2.5f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[57]; p.category="Vocals"; p.name="Choir space"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,90.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,350.0f,-1.4f,0.85f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,10500.0f,1.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[58]; p.category="Vocals"; p.name="Radio voice"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,350.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,3000.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1400.0f,2.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[59]; p.category="Keys"; p.name="Piano mix space"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,70.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,280.0f,-1.5f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,3000.0f,1.2f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[60]; p.category="Keys"; p.name="Felt piano softness"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,210.0f,-1.0f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,5000.0f,-2.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[61]; p.category="Keys"; p.name="Electric piano bite"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,450.0f,-1.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,2.0f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[62]; p.category="Keys"; p.name="Organ leveling"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,750.0f,0.0f,1.0f,2.0f,-3.0f,-20.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,3000.0f,-1.0f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[63]; p.category="Synth"; p.name="Pad background"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,180.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,3200.0f,-2.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[64]; p.category="Synth"; p.name="Pluck separation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::mid,400.0f,-1.2f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::side,4500.0f,1.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[65]; p.category="Synth"; p.name="Wide warm texture"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,150.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::side,2500.0f,-1.0f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[66]; p.category="Synth"; p.name="Lead spectral smoothing"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,1500.0f,6500.0f,3.5f);
}
{ auto& p=result[67]; p.category="Brass"; p.name="Sax resonance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,2700.0f,0.0f,2.4f,2.0f,-4.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[68]; p.category="Brass"; p.name="Trumpet detail"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,170.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,6500.0f,1.4f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[69]; p.category="Strings"; p.name="Section warmth"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,120.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2400.0f,-1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,10000.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[70]; p.category="Strings"; p.name="Bowed edge restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,2200.0f,5500.0f,3.0f);
}
{ auto& p=result[71]; p.category="Sends"; p.name="Reverb cleanup"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,210.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,7500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[72]; p.category="Sends"; p.name="Delay mid focus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,350.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,4500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::side,650.0f,-1.5f,1.1f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[73]; p.category="Creative"; p.name="Small loudspeaker"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,450.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,3500.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1600.0f,3.0f,1.4f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[74]; p.category="Creative"; p.name="Dark ambience"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,120.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,2500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[75]; p.category="Creative"; p.name="Resonant color"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,1100.0f,5.0f,4.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2800.0f,-4.0f,3.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[76]; p.category="Utility"; p.name="Speech band check"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,180.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,4500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[77]; p.category="Utility"; p.name="DC and infrasonic guard"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,12.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[78]; p.category="Templates"; p.name="Four dynamic starters"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,85.0f,0.0f,1.0f,2.0f,-2.0f,-18.0f,2.0f,35.0f,180.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,350.0f,0.0f,1.0f,2.0f,-2.0f,-24.0f,2.0f,20.0f,160.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,2700.0f,0.0f,1.0f,2.0f,-2.0f,-24.0f,2.0f,8.0f,90.0f);
put(p.controls,3,SlotShape::highShelf,Placement::stereo,8000.0f,0.0f,0.707f,2.0f,-2.0f,-26.0f,2.0f,4.0f,80.0f);
}
{ auto& p=result[79]; p.category="Mastering"; p.name="Subtle bass foundation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,52.0f,0.6f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,170.0f,-0.4f,0.85f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[80]; p.category="Mastering"; p.name="Dense mix relief"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,290.0f,-0.9f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1200.0f,-0.4f,0.7f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,10500.0f,0.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[81]; p.category="Mastering"; p.name="Bright mix tempering"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,7200.0f,-0.9f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,3200.0f,-0.5f,1.3f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[82]; p.category="Mastering"; p.name="Vocal presence polish"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,210.0f,-0.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,0.5f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,12500.0f,0.4f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[83]; p.category="Mastering"; p.name="Low-end translation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,18.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,130.0f,0.5f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,55.0f,0.0f,1.0f,2.0f,-1.5f,-18.0f,2.0f,40.0f,220.0f);
}
{ auto& p=result[84]; p.category="Mastering"; p.name="Upper mid peak restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,3100.0f,0.0f,1.5f,2.0f,-1.6f,-22.0f,2.5f,8.0f,100.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,4800.0f,0.0f,1.8f,2.0f,-1.0f,-25.0f,2.0f,5.0f,80.0f);
}
{ auto& p=result[85]; p.category="Mastering"; p.name="Broad dark balance"; p.controls.fixed.base.phase=1.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,130.0f,0.4f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,5300.0f,-0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[86]; p.category="Mastering"; p.name="Analog air lift"; p.controls.fixed.base.phase=1.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,420.0f,-0.4f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,13500.0f,0.9f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[87]; p.category="Mastering"; p.name="Linear bass correction"; p.controls.fixed.base.phase=2.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,95.0f,-0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,210.0f,-0.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[88]; p.category="Mastering"; p.name="Linear high-end balance"; p.controls.fixed.base.phase=2.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,3700.0f,-0.7f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,12000.0f,0.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[89]; p.category="Mastering"; p.name="Spectral bass definition"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,24.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
spectralNode(p.controls,1,80.0f,280.0f,1.4f);
}
{ auto& p=result[90]; p.category="Mastering"; p.name="Spectral upper-mid polish"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,10000.0f,0.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
spectralNode(p.controls,1,1800.0f,4100.0f,1.3f);
spectralNode(p.controls,2,4200.0f,9000.0f,1.1f);
}
{ auto& p=result[91]; p.category="Mastering"; p.name="Transient treble guard"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,9000.0f,0.0f,0.707f,2.0f,-1.8f,-22.0f,2.5f,2.0f,65.0f);
}
{ auto& p=result[92]; p.category="Mix Bus"; p.name="Warm group balance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,130.0f,0.9f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,8500.0f,-0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[93]; p.category="Mix Bus"; p.name="Center articulation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::mid,1500.0f,1.0f,0.85f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::mid,270.0f,-0.8f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[94]; p.category="Mix Bus"; p.name="Peripheral glare control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::side,3900.0f,0.0f,1.3f,2.0f,-2.5f,-23.0f,3.0f,7.0f,130.0f);
}
{ auto& p=result[95]; p.category="Mix Bus"; p.name="Parallel return focus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,90.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,11500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1800.0f,1.2f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[96]; p.category="Mix Bus"; p.name="Low-end peak containment"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,120.0f,0.0f,0.707f,2.0f,-2.4f,-18.0f,3.0f,25.0f,210.0f);
}
{ auto& p=result[97]; p.category="Mix Bus"; p.name="Bright percussion restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,7500.0f,0.0f,0.707f,2.0f,-2.7f,-23.0f,3.0f,3.0f,80.0f);
}
{ auto& p=result[98]; p.category="Mix Bus"; p.name="Stereo low-mid relief"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::side,320.0f,-1.4f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::mid,180.0f,-0.6f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[99]; p.category="Mix Bus"; p.name="Linear broad contour"; p.controls.fixed.base.phase=2.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,110.0f,0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,520.0f,-0.7f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,9500.0f,0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[100]; p.category="Mix Bus"; p.name="Piano and vocal space"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,230.0f,-1.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2200.0f,-1.5f,1.4f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[101]; p.category="Mix Bus"; p.name="Cohesive spectral top"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,4200.0f,13000.0f,2.2f);
}
{ auto& p=result[102]; p.category="Vocals"; p.name="Baritone chest restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,65.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,155.0f,0.0f,1.0f,2.0f,-3.0f,-23.0f,3.0f,20.0f,150.0f);
}
{ auto& p=result[103]; p.category="Vocals"; p.name="Tenor definition"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,82.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,330.0f,-2.0f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,2400.0f,1.3f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[104]; p.category="Vocals"; p.name="Alto warmth"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,95.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,230.0f,1.4f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,3400.0f,-1.4f,1.3f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[105]; p.category="Vocals"; p.name="Soprano edge control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,110.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,3300.0f,0.0f,1.6f,2.0f,-3.5f,-25.0f,3.0f,5.0f,100.0f);
}
{ auto& p=result[106]; p.category="Vocals"; p.name="Spoken word clarity"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,85.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,240.0f,-2.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,2100.0f,1.8f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[107]; p.category="Vocals"; p.name="Close mic proximity"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,180.0f,0.0f,0.707f,2.0f,-4.0f,-22.0f,3.0f,35.0f,220.0f);
put(p.controls,1,SlotShape::lowCut,Placement::stereo,55.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[108]; p.category="Vocals"; p.name="Breath peak reduction"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,7800.0f,15000.0f,3.8f);
}
{ auto& p=result[109]; p.category="Vocals"; p.name="Mouth resonance control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,950.0f,0.0f,3.0f,2.0f,-4.0f,-28.0f,3.0f,4.0f,80.0f);
}
{ auto& p=result[110]; p.category="Vocals"; p.name="Double-track softness"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,130.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2200.0f,-1.8f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,9000.0f,-1.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[111]; p.category="Vocals"; p.name="Backing harmony width"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,150.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::side,8000.0f,1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::mid,1800.0f,-1.2f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[112]; p.category="Vocals"; p.name="Rap articulation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,75.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,450.0f,-1.8f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,2900.0f,2.0f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[113]; p.category="Vocals"; p.name="Soft lead air"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,270.0f,-1.0f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,12500.0f,1.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[114]; p.category="Vocals"; p.name="Telephone double"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,420.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,2900.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1300.0f,2.0f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[115]; p.category="Vocals"; p.name="Vocal resonance sweep starter"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,650.0f,0.0f,4.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1700.0f,0.0f,4.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,3900.0f,0.0f,4.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[116]; p.category="Drums"; p.name="Kick click restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,4200.0f,0.0f,1.7f,2.0f,-3.5f,-24.0f,3.0f,2.0f,70.0f);
}
{ auto& p=result[117]; p.category="Drums"; p.name="Snare boxiness"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,520.0f,-3.0f,1.5f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,210.0f,1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[118]; p.category="Drums"; p.name="Tom ring adaptive"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,390.0f,0.0f,3.5f,2.0f,-5.0f,-22.0f,4.0f,6.0f,180.0f);
adapt(p.controls,0,true,false,false);
}
{ auto& p=result[119]; p.category="Drums"; p.name="Ride bell smoothing"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,2400.0f,7500.0f,3.5f);
}
{ auto& p=result[120]; p.category="Drums"; p.name="Shaker separation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,700.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,10000.0f,-1.4f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[121]; p.category="Drums"; p.name="Room mic low-end control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,150.0f,0.0f,0.707f,2.0f,-4.0f,-18.0f,3.0f,20.0f,250.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,340.0f,-1.4f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[122]; p.category="Bass"; p.name="Fingerstyle note clarity"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,190.0f,-1.8f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,800.0f,1.5f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[123]; p.category="Bass"; p.name="Pick attack restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,2500.0f,0.0f,1.6f,2.0f,-3.0f,-24.0f,3.0f,2.0f,70.0f);
}
{ auto& p=result[124]; p.category="Bass"; p.name="Slap top-end control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,1100.0f,1.0f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,6500.0f,0.0f,0.707f,2.0f,-3.0f,-25.0f,3.0f,2.0f,90.0f);
}
{ auto& p=result[125]; p.category="Bass"; p.name="Fretless mid voice"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,650.0f,1.5f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,210.0f,-1.2f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[126]; p.category="Bass"; p.name="Sub octave stability"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,20.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,45.0f,0.0f,1.0f,2.0f,-3.0f,-15.0f,2.5f,40.0f,240.0f);
}
{ auto& p=result[127]; p.category="Bass"; p.name="Distorted bass fizz"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highCut,Placement::stereo,9500.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
spectralNode(p.controls,1,2300.0f,6800.0f,4.0f);
}
{ auto& p=result[128]; p.category="Bass"; p.name="Kick pocket external"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,65.0f,0.0f,1.1f,2.0f,-4.0f,-25.0f,4.0f,8.0f,130.0f);
p.controls.fixed.base.bands[0][source]=2.0f;
}
{ auto& p=result[129]; p.category="Guitar"; p.name="Steel string sparkle"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,95.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,210.0f,-1.7f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,10500.0f,1.3f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[130]; p.category="Guitar"; p.name="Fingerpicked body"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,75.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,150.0f,1.1f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,2600.0f,-1.0f,1.3f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[131]; p.category="Guitar"; p.name="Clean electric glass"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,90.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,550.0f,-1.2f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,3200.0f,1.7f,0.85f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[132]; p.category="Guitar"; p.name="Palm mute resonance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,140.0f,0.0f,1.8f,2.0f,-4.0f,-20.0f,3.0f,8.0f,130.0f);
}
{ auto& p=result[133]; p.category="Guitar"; p.name="Lead sustain contour"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,950.0f,1.8f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,3500.0f,-1.1f,1.3f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highCut,Placement::stereo,11000.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[134]; p.category="Guitar"; p.name="Cabinet narrow whistle"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,3600.0f,0.0f,5.0f,2.0f,-4.0f,-27.0f,4.0f,3.0f,90.0f);
}
{ auto& p=result[135]; p.category="Guitar"; p.name="Stereo double low mids"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::side,280.0f,-1.7f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::mid,140.0f,-0.9f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[136]; p.category="Keys"; p.name="Grand piano bass restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,105.0f,0.0f,1.0f,2.0f,-2.8f,-21.0f,3.0f,25.0f,210.0f);
}
{ auto& p=result[137]; p.category="Keys"; p.name="Grand piano hammer control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,2900.0f,0.0f,1.4f,2.0f,-3.0f,-25.0f,3.0f,3.0f,110.0f);
}
{ auto& p=result[138]; p.category="Keys"; p.name="Upright boxiness"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,410.0f,-2.3f,1.3f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,8500.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[139]; p.category="Keys"; p.name="Electric piano bell peaks"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,1700.0f,5700.0f,3.0f);
}
{ auto& p=result[140]; p.category="Keys"; p.name="Clavinet rhythmic edge"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,110.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,1800.0f,1.5f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::stereo,7000.0f,-1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[141]; p.category="Keys"; p.name="Stereo piano center space"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::mid,1900.0f,-1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::side,9500.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[142]; p.category="Synth"; p.name="Arp sparkle control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,8500.0f,0.0f,0.707f,2.0f,-2.5f,-24.0f,3.0f,3.0f,85.0f);
}
{ auto& p=result[143]; p.category="Synth"; p.name="Supersaw low-mid clearance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::stereo,280.0f,-2.1f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::side,150.0f,-1.1f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[144]; p.category="Synth"; p.name="FM metallic restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,2200.0f,11500.0f,4.0f);
}
{ auto& p=result[145]; p.category="Synth"; p.name="Mono lead projection"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,900.0f,1.2f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2400.0f,1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::lowCut,Placement::stereo,100.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[146]; p.category="Synth"; p.name="Ambient pad spectral space"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,150.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
spectralNode(p.controls,1,450.0f,1600.0f,2.1f);
spectralNode(p.controls,2,2200.0f,5500.0f,2.0f);
}
{ auto& p=result[147]; p.category="Synth"; p.name="Chiptune softening"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,4500.0f,-2.2f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2800.0f,0.0f,1.5f,2.0f,-2.5f,-23.0f,3.0f,2.0f,60.0f);
}
{ auto& p=result[148]; p.category="Brass"; p.name="Trombone low-mid definition"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,65.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,360.0f,-1.6f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1600.0f,1.0f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[149]; p.category="Brass"; p.name="Horn edge restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,2100.0f,0.0f,1.6f,2.0f,-3.0f,-22.0f,3.0f,10.0f,150.0f);
}
{ auto& p=result[150]; p.category="Brass"; p.name="Brass section brilliance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,480.0f,-1.3f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,8500.0f,1.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[151]; p.category="Strings"; p.name="Violin bow brightness"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,3400.0f,0.0f,1.6f,2.0f,-3.0f,-25.0f,3.0f,5.0f,110.0f);
}
{ auto& p=result[152]; p.category="Strings"; p.name="Cello body articulation"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,48.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,180.0f,-1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1100.0f,1.1f,0.9f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[153]; p.category="Strings"; p.name="Stereo section air"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::highShelf,Placement::side,10500.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::mid,300.0f,-1.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[154]; p.category="Dynamic EQ"; p.name="Low shelf adaptive cut"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,140.0f,0.0f,0.707f,2.0f,-4.0f,-22.0f,3.0f,25.0f,220.0f);
adapt(p.controls,0,true,false,true);
}
{ auto& p=result[155]; p.category="Dynamic EQ"; p.name="High shelf adaptive cut"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,7000.0f,0.0f,0.707f,2.0f,-4.0f,-25.0f,3.0f,4.0f,100.0f);
adapt(p.controls,0,true,false,false);
}
{ auto& p=result[156]; p.category="Dynamic EQ"; p.name="Dynamic bass emphasis"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,90.0f,0.0f,0.9f,2.0f,2.0f,-25.0f,2.0f,35.0f,180.0f);
}
{ auto& p=result[157]; p.category="Dynamic EQ"; p.name="Dynamic presence emphasis"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,2200.0f,0.0f,1.0f,2.0f,2.0f,-28.0f,2.0f,12.0f,120.0f);
}
{ auto& p=result[158]; p.category="Dynamic EQ"; p.name="Fast transient tame"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,3800.0f,0.0f,1.8f,2.0f,-5.0f,-23.0f,4.0f,1.0f,60.0f);
}
{ auto& p=result[159]; p.category="Dynamic EQ"; p.name="Slow tonal leveling"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,310.0f,0.0f,0.8f,2.0f,-3.0f,-25.0f,2.0f,100.0f,550.0f);
adapt(p.controls,0,false,false,true);
}
{ auto& p=result[160]; p.category="Dynamic EQ"; p.name="Tight resonance guard"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,780.0f,0.0f,7.0f,2.0f,-6.0f,-30.0f,4.0f,7.0f,140.0f);
}
{ auto& p=result[161]; p.category="Dynamic EQ"; p.name="Dual de-esser"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,5200.0f,0.0f,2.0f,2.0f,-4.0f,-25.0f,3.0f,2.0f,80.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,9500.0f,0.0f,2.0f,2.0f,-3.0f,-27.0f,3.0f,2.0f,75.0f);
}
{ auto& p=result[162]; p.category="Dynamic EQ"; p.name="Low mid RMS balance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,260.0f,0.0f,1.0f,2.0f,-3.0f,-26.0f,2.5f,35.0f,220.0f);
p.controls.fixed.base.bands[0][detector]=1.0f;
}
{ auto& p=result[163]; p.category="Dynamic EQ"; p.name="Adaptive brightness"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,9500.0f,0.0f,0.707f,2.0f,-3.0f,-25.0f,3.0f,5.0f,150.0f);
p.controls.fixed.base.bands[0][autoThreshold]=1.0f;
adapt(p.controls,0,true,true,false);
}
{ auto& p=result[164]; p.category="Dynamic EQ"; p.name="Automatic envelope starter"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,1700.0f,0.0f,1.2f,2.0f,-3.0f,-26.0f,3.0f,10.0f,130.0f);
p.controls.fixed.base.bands[0][autoTiming]=1.0f;
}
{ auto& p=result[165]; p.category="Dynamic EQ"; p.name="External vocal pocket"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,2400.0f,0.0f,1.0f,2.0f,-4.0f,-27.0f,3.0f,12.0f,160.0f);
p.controls.fixed.base.bands[0][source]=2.0f;
}
{ auto& p=result[166]; p.category="Dynamic EQ"; p.name="Pre-chain bass detector"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,115.0f,0.0f,0.707f,2.0f,-3.0f,-18.0f,3.0f,30.0f,200.0f);
p.controls.fixed.base.bands[0][source]=1.0f;
}
{ auto& p=result[167]; p.category="Dynamic EQ"; p.name="Stereo side peak restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::side,5200.0f,0.0f,1.8f,2.0f,-3.0f,-25.0f,3.0f,4.0f,120.0f);
}
{ auto& p=result[168]; p.category="Dynamic EQ"; p.name="Four-zone adaptive contour"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,85.0f,0.0f,1.0f,2.0f,-2.0f,-20.0f,2.0f,25.0f,200.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,320.0f,0.0f,1.0f,2.0f,-2.0f,-24.0f,2.0f,25.0f,180.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,2400.0f,0.0f,1.0f,2.0f,-2.0f,-25.0f,2.0f,8.0f,110.0f);
put(p.controls,3,SlotShape::highShelf,Placement::stereo,9000.0f,0.0f,0.707f,2.0f,-2.0f,-27.0f,2.0f,4.0f,90.0f);
adapt(p.controls,0,true,false,true);
adapt(p.controls,1,true,false,true);
adapt(p.controls,2,true,false,false);
adapt(p.controls,3,true,false,false);
}
{ auto& p=result[169]; p.category="Spectral Dynamics"; p.name="Sub resonance focus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,35.0f,100.0f,3.0f);
}
{ auto& p=result[170]; p.category="Spectral Dynamics"; p.name="Bass note smoothing"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,100.0f,260.0f,3.0f);
}
{ auto& p=result[171]; p.category="Spectral Dynamics"; p.name="Low-mid room resonance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,220.0f,620.0f,4.0f);
}
{ auto& p=result[172]; p.category="Spectral Dynamics"; p.name="Boxy midrange restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,480.0f,1000.0f,3.5f);
}
{ auto& p=result[173]; p.category="Spectral Dynamics"; p.name="Nasal overtone control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,850.0f,1900.0f,4.0f);
}
{ auto& p=result[174]; p.category="Spectral Dynamics"; p.name="Presence peak control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,1600.0f,3300.0f,3.5f);
}
{ auto& p=result[175]; p.category="Spectral Dynamics"; p.name="Upper mid bite restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,3200.0f,5500.0f,4.0f);
}
{ auto& p=result[176]; p.category="Spectral Dynamics"; p.name="Sibilance narrow focus"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,5600.0f,8200.0f,5.0f);
}
{ auto& p=result[177]; p.category="Spectral Dynamics"; p.name="Air band smoothing"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,9800.0f,16000.0f,3.0f);
}
{ auto& p=result[178]; p.category="Spectral Dynamics"; p.name="Broad resonance scan"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,150.0f,14000.0f,2.5f);
}
{ auto& p=result[179]; p.category="Spectral Dynamics"; p.name="Dual range precision"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,250.0f,750.0f,3.0f);
spectralNode(p.controls,1,2500.0f,6000.0f,3.0f);
}
{ auto& p=result[180]; p.category="Spectral Dynamics"; p.name="Three-zone refinement"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,100.0f,350.0f,2.0f);
spectralNode(p.controls,1,700.0f,2600.0f,2.0f);
spectralNode(p.controls,2,3800.0f,12000.0f,2.0f);
}
{ auto& p=result[181]; p.category="Spectral Dynamics"; p.name="Linear polish plus peaks"; p.controls.fixed.base.phase=2.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,10500.0f,0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
spectralNode(p.controls,1,2200.0f,7500.0f,2.0f);
}
{ auto& p=result[182]; p.category="Spectral Dynamics"; p.name="Unlinked stereo detail"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectral(p.controls,0,1800.0f,9500.0f,3.0f,8.0f);
p.controls.fixed.spectral[0][spLink]=0.0f;
}
{ auto& p=result[183]; p.category="Spectral Dynamics"; p.name="Pre-chain overtone restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,1200.0f,6500.0f,3.0f,KeySource::pre);
}
{ auto& p=result[184]; p.category="Mid/Side"; p.name="Center low-end clarity"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::mid,125.0f,-1.4f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[185]; p.category="Mid/Side"; p.name="Side sub removal"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::lowCut,Placement::side,75.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[186]; p.category="Mid/Side"; p.name="Center vocal lift"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::mid,1900.0f,1.2f,0.85f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[187]; p.category="Mid/Side"; p.name="Side low-mid declutter"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::side,330.0f,-2.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[188]; p.category="Mid/Side"; p.name="Center sibilance control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::bell,Placement::mid,6900.0f,0.0f,1.5f,2.0f,-3.0f,-25.0f,3.0f,3.0f,90.0f);
}
{ auto& p=result[189]; p.category="Mid/Side"; p.name="Side transient softener"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::highShelf,Placement::side,7800.0f,0.0f,0.707f,2.0f,-2.5f,-24.0f,3.0f,3.0f,80.0f);
}
{ auto& p=result[190]; p.category="Mid/Side"; p.name="Left tonal correction"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::left,600.0f,-1.5f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::left,10000.0f,0.7f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[191]; p.category="Mid/Side"; p.name="Right tonal correction"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::lowShelf,Placement::right,130.0f,-1.2f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::right,2900.0f,0.8f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[192]; p.category="Mid/Side"; p.name="Linear side ambience"; p.controls.fixed.base.phase=2.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::highShelf,Placement::side,8800.0f,1.1f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::side,380.0f,-0.8f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[193]; p.category="Mid/Side"; p.name="Center weight side openness"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=true;
put(p.controls,0,SlotShape::lowShelf,Placement::mid,85.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::side,220.0f,-1.1f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::highShelf,Placement::side,10000.0f,0.8f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[194]; p.category="Sends"; p.name="Dark plate return"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,240.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,6200.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[195]; p.category="Sends"; p.name="Bright short room"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,320.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highShelf,Placement::stereo,7800.0f,1.4f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[196]; p.category="Sends"; p.name="Dub delay tone"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,180.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,3200.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,700.0f,2.0f,1.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[197]; p.category="Sends"; p.name="Reverb resonance restraint"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
spectralNode(p.controls,0,900.0f,5200.0f,3.0f);
}
{ auto& p=result[198]; p.category="Creative"; p.name="AM radio narrow"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,360.0f,0.0f,0.707f,6.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,2600.0f,0.0f,0.707f,6.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1150.0f,3.0f,1.4f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[199]; p.category="Creative"; p.name="Underwater contour"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highCut,Placement::stereo,850.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,260.0f,3.0f,1.2f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[200]; p.category="Creative"; p.name="Thin cassette speaker"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,260.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::highCut,Placement::stereo,5400.0f,0.0f,0.707f,4.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,1700.0f,2.5f,1.3f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[201]; p.category="Creative"; p.name="Comb-like notches"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::notch,Placement::stereo,420.0f,0.0f,7.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::notch,Placement::stereo,840.0f,0.0f,8.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::notch,Placement::stereo,1680.0f,0.0f,9.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,3,SlotShape::notch,Placement::stereo,3360.0f,0.0f,10.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[202]; p.category="Creative"; p.name="Bright metallic accent"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,1600.0f,3.0f,4.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2900.0f,-3.0f,4.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,2,SlotShape::bell,Placement::stereo,5200.0f,3.0f,4.0f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[203]; p.category="Creative"; p.name="Phase rotation audition"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::allPass,Placement::stereo,180.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::allPass,Placement::stereo,1800.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
}
{ auto& p=result[204]; p.category="Hybrid EQ"; p.name="Mastering Intelligent Polish"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,11000.0f,0.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,180.0f,0.0f,0.9f,2.0f,-1.5f,-23.0f,2.0f,30.0f,200.0f);
adapt(p.controls,1,true,false,true);
spectralNode(p.controls,2,2200.0f,6500.0f,1.5f);
}
{ auto& p=result[205]; p.category="Hybrid EQ"; p.name="Vocal Adaptive Clarity"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,80.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,250.0f,0.0f,1.1f,2.0f,-3.0f,-25.0f,3.0f,25.0f,160.0f);
adapt(p.controls,1,true,false,true);
spectralNode(p.controls,2,4800.0f,10500.0f,3.5f);
}
{ auto& p=result[206]; p.category="Hybrid EQ"; p.name="Transparent Resonance Control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::bell,Placement::stereo,350.0f,-0.5f,0.8f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,800.0f,0.0f,2.0f,2.0f,-2.0f,-26.0f,2.5f,12.0f,150.0f);
adapt(p.controls,1,true,false,false);
spectralNode(p.controls,2,1000.0f,8000.0f,2.0f);
}
{ auto& p=result[207]; p.category="Hybrid EQ"; p.name="Orchestral Refinement"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,10000.0f,0.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,180.0f,0.0f,0.8f,2.0f,-1.5f,-24.0f,2.0f,45.0f,300.0f);
adapt(p.controls,1,true,false,true);
spectralNode(p.controls,2,2200.0f,5600.0f,2.0f);
}
{ auto& p=result[208]; p.category="Hybrid EQ"; p.name="EDM Mastering Control"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowShelf,Placement::stereo,70.0f,0.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,95.0f,0.0f,1.0f,2.0f,-2.5f,-20.0f,2.5f,30.0f,180.0f);
adapt(p.controls,1,true,false,true);
put(p.controls,2,SlotShape::bell,Placement::stereo,3000.0f,0.0f,1.2f,2.0f,-1.5f,-24.0f,3.0f,5.0f,100.0f);
spectralNode(p.controls,3,5000.0f,12000.0f,2.0f);
}
{ auto& p=result[209]; p.category="Hybrid EQ"; p.name="Natural Acoustic Balance"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,55.0f,0.0f,0.707f,1.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,220.0f,0.0f,1.1f,2.0f,-2.5f,-24.0f,2.5f,30.0f,200.0f);
adapt(p.controls,1,true,false,true);
spectralNode(p.controls,2,2300.0f,6500.0f,2.5f);
}
{ auto& p=result[210]; p.category="Hybrid EQ"; p.name="Adaptive De-Harsh"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::highShelf,Placement::stereo,10000.0f,-0.5f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,2800.0f,0.0f,1.1f,2.0f,-2.5f,-25.0f,3.0f,5.0f,120.0f);
adapt(p.controls,1,true,true,false);
spectralNode(p.controls,2,1800.0f,6500.0f,3.0f);
}
{ auto& p=result[211]; p.category="Hybrid EQ"; p.name="Spectral & Dynamic De-Esser"; p.controls.fixed.base.phase=0.0f; p.stereoOnly=false;
put(p.controls,0,SlotShape::lowCut,Placement::stereo,75.0f,0.0f,0.707f,2.0f,0.0f,-24.0f,3.0f,12.0f,120.0f);
put(p.controls,1,SlotShape::bell,Placement::stereo,6500.0f,0.0f,2.2f,2.0f,-3.0f,-27.0f,3.0f,2.0f,80.0f);
spectralNode(p.controls,2,8000.0f,12500.0f,2.5f);
}
return result; }
}
