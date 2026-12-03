#include "DSP/Chain/ModuleChain.h"
#include "DSP/EQ/FixedLatencyEQModule.h"
#include "SynthCatTest.h"
#include <cmath>
#include <memory>
namespace {
using namespace synthcat::dsp;
using namespace synthcat::eq;
class EQFixedLatencyIntegrationTests final : public synthcat::test::SynthCatTest {
public:
 EQFixedLatencyIntegrationTests():SynthCatTest("Phase 8.9b: fixed latency EQ chain probe"){}
 void runTest() override {
   begin("Module latency, global/local dry alignment and neutral impulse");
   for(int width:{1,2})for(auto mode:{HostEQMode::minimum,HostEQMode::analogExperimental,HostEQMode::linear})for(bool spectral:{false,true})for(int bypass:{0,1,2}){
     FixedEQConfiguration cfg;cfg.mode=mode;cfg.resolution=LinearResolution::low;cfg.spectralEnabled=spectral;
     ModuleChain chain;auto m=std::make_unique<FixedLatencyEQModule>(cfg);auto* probe=m.get();
     expect(chain.addModule({"eq_fixed_probe","EQ fixed probe",Anchor::None,true},std::move(m))>=0);
     if(bypass==1)chain.setModuleBypass("eq_fixed_probe",true);
     if(bypass==2)chain.setGlobalBypass(true);
     chain.prepare(48000.,width);const int latency=(mode==HostEQMode::linear?768:0)+(spectral?2560:0);
     expect(probe->isReady());expectEquals(chain.getLatencySamples(),latency);
     juce::AudioBuffer<float> b(width,latency+4097);b.clear();b.setSample(0,0,.5f);
     // Large and variable host chunks; the chain handles kMaxChunk.
     for(int off=0;off<b.getNumSamples();){const int n=std::min(5003,b.getNumSamples()-off);float* p[2]={b.getWritePointer(0,off),width==2?b.getWritePointer(1,off):nullptr};chain.process(p,width,n);off+=n;}
     double maxErr=0.;for(int i=0;i<b.getNumSamples();++i){maxErr=std::max(maxErr,std::abs(double(b.getSample(0,i))-(i==latency?.5:0.)));if(width==2)maxErr=std::max(maxErr,std::abs(double(b.getSample(1,i))));}
     expect(maxErr<1e-6);expectEquals(chain.getLatencySamples(),latency);
   }
   begin("Reject unsupported configuration without publishing fictitious latency");
   FixedEQConfiguration bad;bad.mode=HostEQMode::linear;bad.eq.audio.slots[0].enabled=true;bad.eq.dynamics[0].enabled=true;
   FixedLatencyEQModule m(bad);m.prepare(48000.,256,2);expect(!m.isReady());expectEquals(m.getLatencySamples(),0);
   begin("Additional prefix reader uses real history without crossing segment bounds");
   SidechainHistory h;expect(h.prepare(1000,64));float pre[64]{},ext[64]{};for(int i=0;i<64;++i){pre[i]=float(i);ext[i]=-float(i);}
   for(int i=0;i<20;++i)expect(h.capture({pre,nullptr},{ext,nullptr},64));
   SidechainContext ctx(h,333);const auto a=ctx.readWithAdditionalLatency(SidechainHistory::Source::external,30,512);
   const auto b=h.read(SidechainHistory::Source::external,845,30);expect(a.channels==b.channels&&a.left==b.left&&a.right==b.right);
   expectEquals(static_cast<int>(ctx.readWithAdditionalLatency(SidechainHistory::Source::pre,64,512).channels),0);
   expectEquals(static_cast<int>(ctx.readWithAdditionalLatency(SidechainHistory::Source::pre,0,static_cast<unsigned>(SidechainHistory::maxDelay)).channels),0);
 }
};
static EQFixedLatencyIntegrationTests instance;
}
