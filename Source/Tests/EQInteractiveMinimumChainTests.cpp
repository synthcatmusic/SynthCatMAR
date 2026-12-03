#include "DSP/Chain/ModuleChain.h"
#include "DSP/EQ/InteractiveMinimumEQModule.h"
#include "SynthCatTest.h"
#include <cmath>
namespace {
using namespace synthcat::dsp;using namespace synthcat::eq;
class EQInteractiveMinimumChainTests final:public synthcat::test::SynthCatTest {
public:EQInteractiveMinimumChainTests():SynthCatTest("Phase 8.9d.2: interactive minimum EQ chain probe"){}
void runTest() override {
 begin("Active edit, fixed latency, aligned local and global bypass");
 for(int width:{1,2})for(int bypass:{0,1,2})for(int budget:{0,4096}){
    constexpr int event=10000,total=28000;FixedEQConfiguration a,b;a.eq.audio.slots[0].enabled=true;a.eq.audio.slots[0].hz=1000.;a.eq.audio.slots[0].gainDb=0.;b=a;b.eq.audio.slots[0].gainDb=-12.;
    ModuleChain chain;auto m=std::make_unique<InteractiveMinimumEQModule>(a,unsigned(budget));auto* probe=m.get();expect(chain.addModule({"eq_interactive_probe","EQ interactive probe",Anchor::None,true},std::move(m))>=0);chain.prepare(48000.,width);expect(probe->isReady());expectEquals(chain.getLatencySamples(),budget);
    juce::AudioBuffer<float> buf(width,total);for(int c=0;c<width;++c)for(int i=0;i<total;++i)buf.setSample(c,i,float(.2*std::sin(2.*3.14159265358979323846*1000.*i/48000.)));
    for(int i=0;i<total;){if(i==event){expect(probe->submit(b)==InteractiveMinimumEQBridge::Submit::accepted);if(bypass==1)chain.setModuleBypass("eq_interactive_probe",true);if(bypass==2)chain.setGlobalBypass(true);}const int n=std::min({1+i%503,total-i,i<event?event-i:total-i});float* p[]{buf.getWritePointer(0,i),width==2?buf.getWritePointer(1,i):nullptr};chain.process(p,width,n);i+=n;}
    double before=0,after=0;for(int i=event-4800;i<event;++i)before+=std::pow(buf.getSample(0,i),2);for(int i=total-4800;i<total;++i)after+=std::pow(buf.getSample(0,i),2);
    expect(std::abs(10.*std::log10(after/before)-(bypass?0.:-12.))<.005);expectEquals(chain.getLatencySamples(),budget);expectEquals(int(probe->appliedRevision()),2);
    double error=0;for(int i=0;i<event;++i){const float ref=i<budget?0.f:float(.2*std::sin(2.*3.14159265358979323846*1000.*(i-budget)/48000.));error=std::max(error,std::abs(double(buf.getSample(0,i))-ref));}expect(error<1e-6);
 }
}
};static EQInteractiveMinimumChainTests instance;
}
