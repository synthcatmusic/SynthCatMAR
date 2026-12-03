#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
#include <thread>
using namespace synthcat::eq;
int main(){
 unsigned long long checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u})for(unsigned n:{1024u,8192u}){
    const unsigned h=n/4,bins=n/2+1;
    SpectralBandConfiguration cfg{};auto& b=cfg[0];b.enabled=true;b.envelope={SpectralEnvelopeShape::bell,750.,2.};b.dynamics.lowHz=0.;b.dynamics.highHz=fs*.5;b.dynamics.attackMs=50.;b.dynamics.releaseMs=100.;
    cfg[1]=b;cfg[2]=b;cfg[2].envelope={SpectralEnvelopeShape::highShelf,3000.,1.};
    OptimizedSpectralMultiDynamics engine;ck(engine.prepare(fs,n,4,ch,cfg));SpectralTimingMailbox mailbox(fs,h,cfg,engine.timingLeaders(),n);
    std::vector<std::complex<double>> l(bins),r(bins);std::vector<double> old(bins);
    auto frame=[&]{for(unsigned k=0;k<bins;++k)l[k]=r[k]={k%11==0?100.:1.,0.};return SpectralFrame{{l.data(),ch==2?r.data():nullptr},bins,ch,n,h,fs,0};};
    engine.process(frame());auto next=cfg;next[0].envelope.hz=2000.;ck(!mailbox.submit(next,true));next[1]=next[0];next[0].envelope.q=next[1].envelope.q=.75;ck(mailbox.submit(next,true));
    auto bad=next;bad[0].envelope.q=0.;ck(!mailbox.submit(bad,true));bad=next;bad[0].envelope.shape=SpectralEnvelopeShape::lowShelf;ck(!mailbox.submit(bad,true));
    ck(engine.beginFrame(frame()));mailbox.consume(engine);ck(mailbox.revision()==0);for(unsigned j=0;j<3;++j)engine.calibrateSource(j);for(unsigned i=0;i<24;++i)engine.processBand(i);engine.finishFrame();
    for(unsigned k=0;k<bins;++k)old[k]=engine.bandAttenuation(0,0,k);
    mailbox.consume(engine);ck(mailbox.revision()==1);engine.process(frame());
    SpectralMultiDynamics oracle;ck(oracle.prepare(fs,n,4,ch,next));oracle.process(frame());
    const double attack=-std::expm1(-1000.*h/(fs*50.)),release=-std::expm1(-1000.*h/(fs*100.));
    for(unsigned k=0;k<bins;++k){const double goal=oracle.bandAttenuation(0,0,k)/attack;double expected=old[k]+(goal-old[k])*(goal>old[k]?attack:release);if(expected<1e-12)expected=0.;ck(std::abs(engine.bandAttenuation(0,0,k)-expected)<1e-10);ck(engine.bandAttenuation(0,0,k)==engine.bandAttenuation(1,0,k));}
    next[0].dynamics.attackMs=next[1].dynamics.attackMs=5.;ck(mailbox.submit(next,true));mailbox.consume(engine);engine.reset();engine.process(frame());ck(oracle.prepare(fs,n,4,ch,next));oracle.process(frame());for(unsigned k=0;k<bins;++k)ck(engine.bandAttenuation(0,0,k)==oracle.bandAttenuation(0,0,k));
 }
 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned ch:{1u,2u}){
    auto controller=std::make_unique<AutomaticEQHostController>();AutomaticHostControls raw;raw.budgetChoice=2;auto& b=raw.fixed.base.bands[7];b[enabled]=1;b[hz]=750;b[range]=-18;raw.fixed.nodeModes[7]=1;
    ck(controller->prepare(fs,ch,raw));auto edit=raw;edit.fixed.base.bands[7][hz]=2000;edit.fixed.base.bands[7][q]=2;ck(spectralMaskOnly(edit,raw));
    auto bad=edit;bad.fixed.base.bands[7][gain]=-1;ck(!spectralMaskOnly(bad,edit));bad=edit;bad.fixed.base.phase=2;ck(!spectralMaskOnly(bad,edit));
    controller->observe(edit);controller->observe(edit);ck(controller->acceptedRevision()==2&&controller->requestedBank().revision==1);
    edit.fixed.base.bands[7][attack]=5;controller->observe(edit);controller->observe(edit);ck(controller->acceptedRevision()==3&&controller->requestedBank().revision==1);
    float l[257],r[257];float* ptr[]{l,r};unsigned count=0;
    for(unsigned off=0;off<24000;off+=257){for(unsigned i=0;i<257;++i){const double t=double(count++)/fs;l[i]=r[i]=float(.3*std::sin(6.283185307179586*2000*t));}ck(controller->processFloat(ptr,ch,257,[](int,unsigned)noexcept{return KeyPair{};}));for(unsigned i=0;i<257;++i)ck(std::isfinite(l[i])&&(ch==1||l[i]==r[i]));}
    auto display=std::make_unique<EQDisplaySnapshot>();ck(controller->tryReadDisplay(*display)&&display->incrementalRevision==2&&display->spectralNodeActive[7]&&display->spectralNodePeak[7]>0.f);ck(controller->latencySamples()==12000&&controller->activeBank().revision==1);
    bad=edit;bad.fixed.base.bands[7][gain]=-1;controller->observe(bad);controller->observe(bad);ck(controller->requestedBank().revision==2);
 }
 {
    SpectralBandConfiguration cfg{};cfg[0].enabled=true;cfg[0].envelope={SpectralEnvelopeShape::bell,1000.,1.};
    OptimizedSpectralMultiDynamics engine;ck(engine.prepare(48000.,1024,4,2,cfg));SpectralTimingMailbox mailbox(48000.,256,cfg,engine.timingLeaders(),1024);
    std::atomic<bool> done{false},valid{true};auto next=cfg;
    std::thread producer([&]{for(unsigned i=0;i<2000;++i){next[0].envelope.hz=100.+i;next[0].envelope.q=.5+.01*(i%100);if(!mailbox.submit(next,true))valid.store(false);}done.store(true,std::memory_order_release);});
    std::vector<std::complex<double>> l(513),r(513);auto frame=[&]{for(unsigned k=0;k<513;++k)l[k]=r[k]={k%11==0?100.:1.,0.};return SpectralFrame{{l.data(),r.data()},513,2,1024,256,48000.,0};};
    std::uint64_t last=0;bool monotonic=true;do{mailbox.consume(engine);engine.process(frame());auto revision=mailbox.revision();monotonic&=revision>=last;last=revision;}while(!done.load(std::memory_order_acquire));producer.join();mailbox.consume(engine);ck(valid.load()&&monotonic&&mailbox.revision()==2000);engine.reset();engine.process(frame());SpectralMultiDynamics oracle;ck(oracle.prepare(48000.,1024,4,2,next));oracle.process(frame());for(unsigned k=0;k<513;++k)ck(engine.bandAttenuation(0,0,k)==oracle.bandAttenuation(0,0,k));
 }
 std::cout<<checks<<" checks passed\n";
}
