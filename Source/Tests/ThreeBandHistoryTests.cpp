#include "PluginProcessor.h"
#include "DSP/Dynamics/ThreeBandModule.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"
namespace {
using H=synthcat::dynamics::ThreeBandHistory;
using Mode=SynthCatProcessor::ExperimentalMultiband;
namespace id=synthcat::params::id;
class ThreeBandHistoryTests final:public synthcat::test::SynthCatTest {
public:
 ThreeBandHistoryTests():SynthCatTest("Phase 7: multiband telemetry"){}
 void runTest() override {
  begin("Processor lifecycle, warm-bypassed telemetry, and fixed bin timing");
  H::Latest latest;H::Snapshot snapshot;
  SynthCatProcessor off;off.prepareToPlay(48000.,257);expect(!off.readMultibandTelemetry(latest)&&!off.readMultibandHistory(snapshot));off.releaseResources();
  for(auto mode:{Mode::minimumPhase,Mode::linearPhase}){
   SynthCatProcessor p(mode);p.prepareToPlay(48000.,257);expect(!p.readMultibandTelemetry(latest)&&!p.readMultibandHistory(snapshot));
   juce::AudioBuffer<float> audio(2,257);juce::MidiBuffer midi;int pos=0;
   for(int b=0;b<50;++b){for(int i=0;i<257;++i){const auto x=float(.6*std::sin(.025*(pos+i)));audio.setSample(0,i,x);audio.setSample(1,i,-x*.5f);}pos+=257;p.processBlock(audio,midi);}
   expect(p.readMultibandTelemetry(latest)&&p.readMultibandHistory(snapshot));expectEquals(static_cast<int>(snapshot.count),pos/480);expect(latest.end==snapshot.end);expectWithinAbsoluteError(latest.secondsPerBin,.01,1e-12);
   expect(latest.bin[0].inputPeak>0.f);expect(latest.bin[0].minGain<1.f);for(auto b:latest.bin){expect(std::isfinite(b.inputPeak)&&std::isfinite(b.outputPeak));expect(b.inputPeak>=0.f&&b.outputPeak>=0.f&&b.minGain>=0.f&&b.minGain<=1.f);}
   p.releaseResources();expect(!p.readMultibandTelemetry(latest)&&!p.readMultibandHistory(snapshot));p.prepareToPlay(96000.,257);expect(!p.readMultibandTelemetry(latest)&&!p.readMultibandHistory(snapshot));p.releaseResources();
  }
  begin("Live switching keeps complete history and bin cadence across reversals");
  for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(int nc:{1,2}){
   SynthCatProcessor p(Mode::selectable);auto set=[&](const char* key,float value){auto* v=p.apvts.getParameter(key);v->setValueNotifyingHost(v->convertTo0to1(value));};
   set(id::multibandLatencyPolicy,1);synthcat::dsp::ThreeBandModule m(synthcat::dsp::ThreeBandModule::Mode::minimumPhase,p.apvts,true);m.prepare(fs,2048,nc);
   H::Snapshot cached,full;H::Latest current;const int bin=static_cast<int>(std::llround(fs*.01));juce::AudioBuffer<float> audio(nc,bin);int frames=0;
   bool valid=true,cadence=true,same=true;long allocations=0;
   auto push=[&](int n){for(int c=0;c<nc;++c)for(int j=0;j<n;++j)audio.setSample(c,j,float(.6*std::sin(.025*(frames+j)))*(c==0?1.f:-.5f));
    synthcat::test::ScopedAllocationCounter counter;m.process(audio.getArrayOfWritePointers(),nc,n);allocations+=counter.finish();frames+=n;
    if(frames>=bin){const bool ok=m.readHistory(cached,true)&&m.readHistory(full)&&m.readTelemetry(current);valid=valid&&ok;if(ok){cadence=cadence&&cached.end==static_cast<std::uint64_t>(frames/bin)&&cached.count==std::min(H::capacity,static_cast<unsigned>(frames/bin))&&current.end==cached.end;
     same=same&&cached.count==full.count&&cached.end==full.end;for(unsigned i=0;i<cached.count;++i)for(unsigned k=0;k<3;++k){const auto& a=cached.bins[i][k];const auto& b=full.bins[i][k];same=same&&a.inputPeak==b.inputPeak&&a.outputPeak==b.outputPeak&&a.minGain==b.minGain;}}}
   };
   for(int b=0;b<520;++b)push(bin);
   for(int b=0;b<18;++b){push(1);set(id::multibandPhase,float((b+1)%2));push(1);set(id::multibandPhase,float(b%2));push(bin-2);}
   expect(valid);expect(cadence);expect(same);expectEquals(static_cast<int>(cached.count),512);if(synthcat::test::trackingAvailable())expectEquals(allocations,0L);
   m.reset();expect(!m.readHistory(cached,true)&&!m.readTelemetry(current));m.process(audio.getArrayOfWritePointers(),nc,bin);expect(m.readHistory(cached,true)&&cached.count==1);
  }
  begin("Incremental snapshot equals full snapshot across wrap, gaps and reset");
  H h;h.prepare(44100.);H::Snapshot cached,full;std::array<double,3> l{},r{},gl{.5,.75,1.},gr{.6,.8,1.},gain{.4,.7,.9};
  for(unsigned n=0;n<1150;++n){
   if(n==610){h.reset();expect(!h.read(cached,true));}
   if(n==950){h.prepare(48000.);expect(!h.read(cached,true));}
   for(unsigned k=0;k<3;++k){l[k]=double(n+k+1)/2000.;r[k]=-l[k]*.5;}
   for(unsigned i=0;i<(n<950?441u:480u);++i)h.push(l,r,gl,gr,gain);
   if(n%7!=0&&n!=609&&n!=610&&n!=950)continue;
   expect(h.read(cached,true)&&h.read(full));expect(cached.end==full.end&&cached.count==full.count&&cached.secondsPerBin==full.secondsPerBin);
   bool same=true;for(unsigned i=0;i<full.count;++i)for(unsigned k=0;k<3;++k){const auto& a=cached.bins[i][k];const auto& b=full.bins[i][k];same=same&&a.inputPeak==b.inputPeak&&a.outputPeak==b.outputPeak&&a.minGain==b.minGain;}
   expect(same);
  }
  // More than a full ring elapses without a reader, so reuse must fall back to a full read.
  for(unsigned n=0;n<600;++n)for(unsigned i=0;i<480;++i)h.push(l,r,gl,gr,gain);
  expect(h.read(cached,true)&&h.read(full));expect(cached.end==full.end&&cached.count==full.count);bool same=true;
  for(unsigned i=0;i<full.count;++i)for(unsigned k=0;k<3;++k)same=same&&cached.bins[i][k].inputPeak==full.bins[i][k].inputPeak&&cached.bins[i][k].outputPeak==full.bins[i][k].outputPeak&&cached.bins[i][k].minGain==full.bins[i][k].minGain;
  expect(same);
  begin("Module history reset and no tracked audio allocations");
  if(!synthcat::test::trackingAvailable()){skip("allocation tracking unavailable");return;}
  SynthCatProcessor p(Mode::minimumPhase);synthcat::dsp::ThreeBandModule m(synthcat::dsp::ThreeBandModule::Mode::minimumPhase,p.apvts);m.prepare(48000.,2048,2);juce::AudioBuffer<float> audio(2,2048);audio.clear();
  synthcat::test::ScopedAllocationCounter counter;m.process(audio.getArrayOfWritePointers(),2,2048);auto allocations=counter.finish();expectEquals(allocations,0L);expect(m.readHistory(snapshot));expectEquals(static_cast<int>(snapshot.count),4);m.reset();expect(!m.readHistory(snapshot)&&!m.readTelemetry(latest));
 }
};
static ThreeBandHistoryTests tests;
}
