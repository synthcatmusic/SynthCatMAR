#include "DSP/Chain/ModuleChain.h"
#include "DSP/EQ/LiveFixedLatencyEQModule.h"
#include "SynthCatTest.h"
#include <cmath>
namespace {
using namespace synthcat::dsp;using namespace synthcat::eq;
class EQLiveFixedLatencyChainTests final:public synthcat::test::SynthCatTest {
public:EQLiveFixedLatencyChainTests():SynthCatTest("Phase 8.9d.1: live aligned EQ chain probe"){}
void runTest() override {
 begin("Mode switch, constant latency, warm bypass and neutral sample alignment");
 for(int width:{1,2})for(int bypass:{0,1,2}){
    constexpr int budget=4096,event=5000,total=26000;FixedEQConfiguration a,b;b.mode=HostEQMode::linear;b.resolution=LinearResolution::low;b.spectralEnabled=true;b.fft=1024;
    ModuleChain chain;auto m=std::make_unique<LiveFixedLatencyEQModule>(a,budget);auto* probe=m.get();expect(chain.addModule({"eq_live_probe","EQ live probe",Anchor::None,true},std::move(m))>=0);chain.prepare(48000.,width);expect(probe->isReady());expectEquals(chain.getLatencySamples(),budget);
    juce::AudioBuffer<float> buf(width,total);for(int c=0;c<width;++c)for(int i=0;i<total;++i)buf.setSample(c,i,float(.2*std::sin((c+1)*.031*i)));
    for(int i=0;i<total;){if(i==event){expect(probe->submit(b)==LiveFixedLatencyEQBridge::Submit::accepted);if(bypass==1)chain.setModuleBypass("eq_live_probe",true);if(bypass==2)chain.setGlobalBypass(true);}const int n=std::min({1+i%503,total-i,i<event?event-i:total-i});float* p[]{buf.getWritePointer(0,i),width==2?buf.getWritePointer(1,i):nullptr};chain.process(p,width,n);i+=n;}
    double error=0;for(int c=0;c<width;++c)for(int i=0;i<total;++i){const float ref=i<budget?0.f:float(.2*std::sin((c+1)*.031*(i-budget)));error=std::max(error,std::abs(double(buf.getSample(c,i))-ref));}
    expect(error<1e-6);expectEquals(chain.getLatencySamples(),budget);expectEquals(int(probe->appliedRevision()),2);
 }
}
};static EQLiveFixedLatencyChainTests instance;
}
