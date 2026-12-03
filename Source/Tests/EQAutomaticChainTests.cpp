#include "DSP/Chain/ModuleChain.h"
#include "DSP/EQ/AutomaticEQModule.h"
#include "SynthCatTest.h"
#include <cmath>
namespace {
using namespace synthcat::dsp;using namespace synthcat::eq;
class EQAutomaticChainTests final:public synthcat::test::SynthCatTest {
public:EQAutomaticChainTests():SynthCatTest("Phase 8.9d.4: automatic EQ strategy native chain probe"){}
void runTest() override {
 begin("Static, dynamic, fixed phase and compensated bypass");
 for(int width:{1,2})for(int bypass:{0,1,2})for(bool silentKey:{false,true}){
    constexpr int budget=4096,step=24000,total=4*step;
    FixedEQConfiguration a;a.eq.audio.slots[0].enabled=true;a.eq.audio.slots[0].hz=1000.;a.eq.audio.slots[0].gainDb=0.;
    auto b=a;auto& d=b.eq.dynamics[0];d.enabled=true;d.source=KeySource::external;d.detector.hz=1000.;d.detector.thresholdDb=-60.;d.detector.rangeDb=0.;d.detector.attackMs=2.;
    auto c=a;c.mode=HostEQMode::linear;c.resolution=LinearResolution::low;c.eq.audio.slots[0].gainDb=-9.;c.spectralEnabled=true;c.fft=1024;
    auto final=a;final.eq.audio.slots[0].gainDb=-6.;
    ModuleChain chain;auto m=std::make_unique<AutomaticEQModule>(a,budget);auto* probe=m.get();expect(chain.addModule({"eq_auto_probe","EQ auto probe",Anchor::None,true},std::move(m))>=0);chain.prepare(48000.,width);expect(probe->isReady());expectEquals(chain.getLatencySamples(),budget);
    juce::AudioBuffer<float> buf(width,total);std::vector<float> aux(total);for(int i=0;i<total;++i){const float x=float(std::sin(6.283185307179586*1000.*i/48000.));aux[i]=silentKey?0.f:.5f*x;for(int ch=0;ch<width;++ch)buf.setSample(ch,i,.2f*x);}
    for(int i=0;i<total;){if(i==step){expect(probe->submit(b)==AutomaticEQBridge::Submit::structural);b.eq.dynamics[0].detector.rangeDb=-12.;expect(probe->submit(b)==AutomaticEQBridge::Submit::hybridIncremental);if(bypass==1)chain.setModuleBypass("eq_auto_probe",true);if(bypass==2)chain.setGlobalBypass(true);}
      if(i==2*step){expect(probe->activeBank().kind==AutomaticEQBridge::Kind::hybridIncremental);expect(probe->submit(c)==AutomaticEQBridge::Submit::structural);}
      if(i==3*step){expect(probe->activeBank().kind==AutomaticEQBridge::Kind::fixed);expect(probe->submit(a)==AutomaticEQBridge::Submit::structural);expect(probe->submit(final)==AutomaticEQBridge::Submit::staticIncremental);}
      const int n=std::min({1+i%503,total-i,step-i%step});float* p[]{buf.getWritePointer(0,i),width==2?buf.getWritePointer(1,i):nullptr};chain.process(p,width,n,{aux.data()+i,nullptr});i+=n;}
    double energy[4]{};for(int k=0;k<4;++k)for(int i=(k+1)*step-4800;i<(k+1)*step;++i)energy[k]+=std::pow(buf.getSample(0,i),2);
    expect(std::abs(10.*std::log10(energy[1]/energy[0])-(bypass||silentKey?0.:-12.))<.005);
    // Low-resolution linear Bell has a small windowing error; verify against a bounded tolerance, not ideal exact gain.
    expect(std::abs(10.*std::log10(energy[2]/energy[0])-(bypass?0.:-9.))<.3);
    expect(std::abs(10.*std::log10(energy[3]/energy[0])-(bypass?0.:-6.))<.005);
    expectEquals(chain.getLatencySamples(),budget);expectEquals(int(probe->activeBank().revision),4);expect(probe->activeBank().kind==AutomaticEQBridge::Kind::staticIncremental);
    double err=0.;for(int i=0;i<step;++i){const float ref=i<budget?0.f:.2f*float(std::sin(6.283185307179586*1000.*(i-budget)/48000.));err=std::max(err,std::abs(double(buf.getSample(0,i))-ref));}expect(err<1e-6);
 }
}
};static EQAutomaticChainTests instance;
}
