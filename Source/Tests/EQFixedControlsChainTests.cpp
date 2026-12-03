#include "DSP/Chain/ModuleChain.h"
#include "DSP/EQ/FixedLatencyEQModule.h"
#include "DSP/EQ/FixedEQHostControls.h"
#include "SynthCatTest.h"
#include <cmath>
namespace {
using namespace synthcat::eq;
using namespace synthcat::dsp;
class EQFixedControlsChainTests final : public synthcat::test::SynthCatTest {
public:
 EQFixedControlsChainTests():SynthCatTest("Phase 8.9c: decoded active EQ in native chain"){}
 void runTest() override {
   constexpr double fs=48000,pi=3.14159265358979323846;
   begin("Active Bell with decoded settings, wet vs aligned bypass");
   for(int mode=0;mode<3;++mode)for(bool bypass:{false,true}){
     FixedHostControls in;in.base.phase=float(mode);in.base.bands[0][enabled]=1;in.base.bands[0][gain]=-12;in.base.bands[0][hz]=1000;
     FixedEQConfiguration cfg;expect(decodeFixedHostControls(in,fs,2,cfg));ModuleChain chain;auto m=std::make_unique<FixedLatencyEQModule>(cfg);auto* probe=m.get();expect(chain.addModule({"eq","EQ",Anchor::None,true},std::move(m))>=0);chain.setModuleBypass("eq",bypass);chain.prepare(fs,2);expect(probe->isReady());expectEquals(chain.getLatencySamples(),mode==2?2304:0);
     juce::AudioBuffer<float> b(2,257);double aa=0,bb=0;for(int off=0;off<257*160;off+=257){for(int j=0;j<257;++j){float x=float(.2*std::sin(2*pi*1000*(off+j)/fs));b.setSample(0,j,x);b.setSample(1,j,-x);}chain.process(b.getArrayOfWritePointers(),2,257);if(off>257*100)for(int j=0;j<257;++j){const double x=.2*std::sin(2*pi*1000*(off+j-chain.getLatencySamples())/fs);aa+=x*x;bb+=double(b.getSample(0,j))*b.getSample(0,j);}}
     expect(aa>0&&bb>0);const double db=10*std::log10(bb/aa);expect(std::abs(db-(bypass?0.:-12.))<.25);
   }
   begin("Active spectral external detector from decoded settings");
   FixedHostControls in;in.global[spectralEnabled]=1;auto& sp=in.spectral[0];sp[spEnabled]=1;sp[spSource]=2;sp[spLow]=1000;sp[spHigh]=3000;sp[spProminence]=0;sp[spAttack]=1;sp[spRelease]=30;sp[spCut]=12;
   FixedEQConfiguration cfg;expect(decodeFixedHostControls(in,fs,1,cfg));ModuleChain chain;auto m=std::make_unique<FixedLatencyEQModule>(cfg);auto* probe=m.get();expect(chain.addModule({"eq","EQ",Anchor::None,true},std::move(m))>=0);chain.prepare(fs,1);expect(probe->isReady());expectEquals(chain.getLatencySamples(),2560);
   juce::AudioBuffer<float> b(1,256);float aux[256]{};double s1=0,c1=0,s2=0,c2=0;unsigned count=0;
   for(int off=0;off<65536;off+=256){for(int j=0;j<256;++j){double t=(off+j)/fs;aux[j]=float(.2*std::sin(2*pi*1875*t));b.setSample(0,j,aux[j]+float(.05*std::sin(2*pi*281.25*t)));}chain.process(b.getArrayOfWritePointers(),1,256,{aux,nullptr});if(off>=32768)for(int j=0;j<256;++j){double t=(off+j-chain.getLatencySamples())/fs,x=b.getSample(0,j);s1+=x*std::sin(2*pi*1875*t);c1+=x*std::cos(2*pi*1875*t);s2+=x*std::sin(2*pi*281.25*t);c2+=x*std::cos(2*pi*281.25*t);++count;}}
   const double a1=2*std::hypot(s1,c1)/count,a2=2*std::hypot(s2,c2)/count;logMessage("Tone amplitudes: "+juce::String(a1,8)+", "+juce::String(a2,8));expect(a1<.1&&a1>.01);expect(std::abs(a2-.05)<.0005);
 }
};
static EQFixedControlsChainTests instance;
}
