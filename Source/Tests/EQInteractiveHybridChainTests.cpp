#include "DSP/Chain/ModuleChain.h"
#include "DSP/EQ/InteractiveHybridEQModule.h"
#include "SynthCatTest.h"
#include <cmath>
namespace {
using namespace synthcat::dsp;using namespace synthcat::eq;
class EQInteractiveHybridChainTests final:public synthcat::test::SynthCatTest {
public:EQInteractiveHybridChainTests():SynthCatTest("Phase 8.9d.3: interactive hybrid EQ chain probe"){}
void runTest() override {
 begin("External dynamic range change, fixed PDC, aligned bypass");
 for(int width:{1,2})for(int bypass:{0,1,2})for(int budget:{0,4096})for(bool silentKey:{false,true}){
    constexpr int event=10000,total=32000;FixedEQConfiguration a,b;a.eq.audio.slots[0].enabled=true;a.eq.audio.slots[0].hz=1000.;a.eq.audio.slots[0].gainDb=0.;auto& d=a.eq.dynamics[0];d.enabled=true;d.source=KeySource::external;d.detector.hz=1000.;d.detector.thresholdDb=-60.;d.detector.rangeDb=0.;d.detector.attackMs=2.;b=a;b.eq.dynamics[0].detector.rangeDb=-12.;
    ModuleChain chain;auto m=std::make_unique<InteractiveHybridEQModule>(a,unsigned(budget));auto* probe=m.get();expect(chain.addModule({"eq_hybrid_probe","EQ hybrid probe",Anchor::None,true},std::move(m))>=0);chain.prepare(48000.,width);expect(probe->isReady());expectEquals(chain.getLatencySamples(),budget);
    juce::AudioBuffer<float> buf(width,total);std::vector<float> aux(total);for(int i=0;i<total;++i){const float x=float(std::sin(6.283185307179586*1000.*i/48000.));aux[i]=silentKey?0.f:.5f*x;for(int c=0;c<width;++c)buf.setSample(c,i,.2f*x);}
    for(int i=0;i<total;){if(i==event){expect(probe->submit(b)==InteractiveHybridEQBridge::Submit::accepted);if(bypass==1)chain.setModuleBypass("eq_hybrid_probe",true);if(bypass==2)chain.setGlobalBypass(true);}const int n=std::min({1+i%503,total-i,i<event?event-i:total-i});float* p[]{buf.getWritePointer(0,i),width==2?buf.getWritePointer(1,i):nullptr};chain.process(p,width,n,{aux.data()+i,nullptr});i+=n;}
    double before=0,after=0;for(int i=event-4800;i<event;++i)before+=std::pow(buf.getSample(0,i),2);for(int i=total-4800;i<total;++i)after+=std::pow(buf.getSample(0,i),2);
    expect(std::abs(10.*std::log10(after/before)-(bypass||silentKey?0.:-12.))<.005);expectEquals(chain.getLatencySamples(),budget);expectEquals(int(probe->adoptedRevision()),2);
    double error=0;for(int i=0;i<event;++i){const float ref=i<budget?0.f:.2f*float(std::sin(6.283185307179586*1000.*(i-budget)/48000.));error=std::max(error,std::abs(double(buf.getSample(0,i))-ref));}expect(error<1e-6);
 }
}
};static EQInteractiveHybridChainTests instance;
}
