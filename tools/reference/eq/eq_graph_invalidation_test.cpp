#include "Source/GUI/Modules/EQGraphModel.h"
#include <iostream>
#include <cstdlib>
using namespace synthcat;
static unsigned checks=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::abort();}}
static bool equalCurves(const gui::EQGraphResult&a,const gui::EQGraphResult&b){return a.valid&&b.valid&&a.left==b.left&&a.right==b.right&&a.bands==b.bands&&a.enabled==b.enabled;}
int main(){for(float phase:{0.f,1.f,2.f}){
 eq::FixedHostControls a;a.base.phase=phase;a.base.bands[0][eq::enabled]=1;a.base.bands[0][eq::gain]=-6;
 check(gui::sameStationaryGraph(a,a));
 for(unsigned i=0;i<eq::slotCount;++i)for(unsigned j=0;j<eq::fieldCount;++j){auto b=a;const auto& f=eq::hostFields[j];b.base.bands[i][j]=a.base.bands[i][j]==f.lo?f.hi:f.lo;check(gui::sameStationaryGraph(a,b)==(j>eq::dynamic));}
 for(unsigned j=0;j<eq::fixedFieldCount;++j){auto b=a;const auto& f=eq::fixedFields[j];b.global[j]=a.global[j]==f.lo?f.hi:f.lo;check(gui::sameStationaryGraph(a,b)==(phase!=2||j!=eq::linearResolution));}
 for(unsigned i=0;i<eq::slotCount;++i)for(unsigned j=0;j<eq::spFieldCount;++j){auto b=a;const auto& f=eq::spFields[j];b.spectral[i][j]=a.spectral[i][j]==f.lo?f.hi:f.lo;check(gui::sameStationaryGraph(a,b));}
 eq::FixedEQConfiguration ac,bc;check(eq::decodeFixedHostControls(a,48000,2,ac));auto b=a;b.base.bands[0][eq::threshold]=-40;b.base.bands[0][eq::release]=250;b.global[eq::spectralFFT]=2;b.global[eq::spectralEnabled]=1;b.spectral[1][eq::spEnabled]=1;b.spectral[1][eq::spCut]=3;
 check(gui::sameStationaryGraph(a,b));check(eq::decodeFixedHostControls(b,48000,2,bc));check(equalCurves(gui::buildEQGraph({ac,48000,2,1}),gui::buildEQGraph({bc,48000,2,2})));
 // No rebuild needed, but invalid spectral edit still must be rejected.
 b.spectral[1][eq::spLow]=9000;check(gui::sameStationaryGraph(a,b));check(!eq::decodeFixedHostControls(b,48000,2,bc));
 b=a;b.base.bands[0][eq::gain]=-12;check(!gui::sameStationaryGraph(a,b));check(eq::decodeFixedHostControls(b,48000,2,bc));check(!equalCurves(gui::buildEQGraph({ac,48000,2,1}),gui::buildEQGraph({bc,48000,2,2})));
 b=a;b.base.phase=phase==0?1:0;check(!gui::sameStationaryGraph(a,b));
 }std::cout<<"PASS "<<checks<<" checks\n";}
