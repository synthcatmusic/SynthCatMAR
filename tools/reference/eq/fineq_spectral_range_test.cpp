#include "Source/GUI/Modules/FineQSpectralRange.h"
#include "Source/GUI/Modules/FineQSpectralTrace.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat;
using namespace gui::fineq;
unsigned long long checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 using namespace eq;
 for(double fs:{44100.,48000.,96000.,192000.,384000.})for(unsigned f:{0u,1u,2u,3u})for(unsigned ch:{1u,2u})for(unsigned shapeId:{0u,1u,2u})for(float depth:{0.f,6.f,30.f})for(float ratioValue:{1.f,4.f}){
    AutomaticHostControls raw;raw.fixed.global[spectralFFT]=float(f);raw.fixed.spectral[0][spEnabled]=1;
    auto& b=raw.fixed.base.bands[7];b[enabled]=1;b[shape]=float(shapeId);b[hz]=1200.f;b[q]=2.f;b[range]=-depth;b[ratio]=ratioValue;raw.fixed.nodeModes[7]=1.f;
    FixedEQConfiguration cfg;ck(decodeUnifiedHostControls(raw.fixed,fs,ch,cfg),"decode");ck(cfg.spectralNodeLane[7]==1,"reserved lane");
    SpectralRangeCache cache;ck(cache.update(raw,fs,ch,7),"new key");const auto& r=cache.get();
    ck(r.valid&&r.slot==7&&r.bins==cfg.fft/2+1&&r.rate==fs&&r.depth==depth,"identity");ck(r.hasCut==(depth>0.f&&ratioValue>1.f),"neutral ratio or depth");
    for(unsigned k=0;k<r.bins;++k){const double freq=k*fs/cfg.fft;const double x=freq>0.?2.*std::log2(freq/1200.):0.;
        const double w=freq==0.?(shapeId==1?1.:0.):shapeId==0?std::exp2(-4.*x*x):shapeId==1?1./(1.+std::pow(81.,x)):1./(1.+std::pow(81.,-x));
        const double expected=ratioValue==1.f?0.:depth*w;ck(std::abs(r.cuts[k]-expected)<2.e-6,"independent envelope");ck(r.cuts[k]>=0.f&&r.cuts[k]<=depth,"bound");}
    ck(!cache.update(raw,fs,ch,7),"unchanged cache");
    std::array<float,321> base{};base.fill(3.f);Viewport view;ck(view.zoom(.5,4.),"zoom");unsigned visited=0;
    ck(visitSpectralTrace(r.cuts,r.bins,fs,base,view,[&](double,double g,double actual){++visited;ck(g==3.&&actual<=g&&actual>=g-depth,"base plus requested ceiling");}),"plot");ck(visited>=2,"endpoints");
    ck(cache.update(raw,fs,ch,0)&&!cache.get().valid,"legacy slot not a spectral node");
    ck(cache.update(raw,fs,ch,7)&&cache.get().valid,"reselect");b[enabled]=0;ck(cache.update(raw,fs,ch,7)&&!cache.get().valid,"disabled");b[enabled]=1;b[range]=1;ck(cache.update(raw,fs,ch,7)&&!cache.get().valid,"positive range rejected");
 }
 // Verify actual completed engine cuts remain below the configured steady-state
 // ceiling when the mask/depth do not change, even with other overlapping lanes.
 for(unsigned fft:{1024u,8192u})for(unsigned ch:{1u,2u})for(unsigned id:{0u,1u,2u}){
    AutomaticHostControls raw;raw.fixed.global[spectralFFT]=fft==1024?0.f:3.f;
    for(unsigned slot:{3u,12u}){auto& b=raw.fixed.base.bands[slot];b[enabled]=1;b[shape]=float(id);b[hz]=slot==3?750.f:6000.f;b[q]=1.5f;b[range]=-18.f;b[ratio]=12.f;b[attack]=.01f;b[release]=1.f;raw.fixed.nodeModes[slot]=1;}
    FixedEQConfiguration c;ck(decodeUnifiedHostControls(raw.fixed,48000.,ch,c),"engine decode");
    OptimizedSpectralMultiDynamics engine;ck(engine.prepare(48000.,fft,c.overlap,ch,c.spectral),"prepare");auto a=buildSpectralRange(c,48000.,3),b=buildSpectralRange(c,48000.,12);const unsigned bins=fft/2+1;
    std::vector<std::complex<double>> l(bins),r(bins);
    for(unsigned frame=0;frame<4;++frame){for(unsigned k=0;k<bins;++k){l[k]=k%11==0?100.:1.;r[k]=k%13==0?80.:1.;}SpectralFrame f{{l.data(),ch==2?r.data():nullptr},bins,ch,fft,fft/c.overlap,48000.,0};engine.process(f);
       for(unsigned k=0;k<bins;++k)for(unsigned j=0;j<ch;++j){ck(engine.bandAttenuation(c.spectralNodeLane[3],j,k)<=double(a.cuts[k])+2.e-6,"actual below A");ck(engine.bandAttenuation(c.spectralNodeLane[12],j,k)<=double(b.cuts[k])+2.e-6,"actual below B");}}
 }
 std::cout<<checks<<" checks passed\n";
}
