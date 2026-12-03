#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include "Source/DSP/EQ/EQResponsePreview.h"
#include <iostream>
#include <thread>
#include <cstdlib>
using namespace synthcat::eq;
unsigned checks=0;
void check(bool b,const char* why){++checks;if(!b){std::cerr<<"FAIL "<<why<<" #"<<checks<<'\n';std::exit(1);}}
void responseTests(){
    for(double fs:{44100.,48000.,96000.,192000.})for(unsigned ch:{1u,2u})for(unsigned mode=0;mode<3;++mode){
        FixedEQConfiguration c;c.mode=static_cast<HostEQMode>(mode);c.resolution=LinearResolution::low;
        auto& b=c.eq.audio.slots[0];b.enabled=true;b.gainDb=-12.;b.hz=1000.;b.q=1.;
        EQResponsePreview preview;check(preview.prepare(fs,ch,c),"prepare curve");EQResponsePreview::Matrix m;
        check(preview.matrix(1000.,m),"center curve");if(mode!=2)check(std::abs(20.*std::log10(std::abs(m[0]))+12.)<.001,"center response");
        else {LinearFIR f;check(designLinearFIR(fs,b,c.resolution,f),"linear reference");check(std::abs(m[0]-f.amplitude(1000.))<1e-10,"actual windowed center");}
        check(m[1]==0.&&m[2]==0.,"stereo isolation");if(ch==2)check(m[0]==m[3],"stereo identity");
        check(!preview.matrix(-1.,m)&&!preview.matrix(fs,m),"frequency bounds");
        if(ch==2){b.placement=Placement::mid;auto& a=c.eq.audio.slots[1];a=b;a.placement=Placement::left;a.gainDb=6.;check(preview.prepare(fs,ch,c),"matrix routing");check(preview.matrix(1000.,m),"matrix sample");check(std::abs(m[1]-m[2])>.01,"ordered noncommuting routing");
            // Measure actual static impulse responses independently in double precision.
            if(mode!=2){PhaseHybridSlotEngine engine;check(engine.configure(fs,ch,c.eq,mode==0?PhaseMode::minimum:PhaseMode::analogExperimental),"reference engine");
                for(unsigned in=0;in<2;++in){engine.reset();EQResponsePreview::Complex a0=0.,a1=0.;for(unsigned n=0;n<32768;++n){const auto y=engine.process({n==0&&in==0?1.:0.,n==0&&in==1?1.:0.});const auto z=std::polar(1.,-2.*linearPi*1000.*n/fs);a0+=y.left*z;a1+=y.right*z;}
                    check(std::abs(a0-m[in])<1e-8&&std::abs(a1-m[2+in])<1e-8,"impulse DFT");}}
            else {LinearMatrixFIR fir;check(designLinearMatrix(fs,ch,c.eq.audio,c.resolution,fir),"FIR reference");for(unsigned j=0;j<4;++j){EQResponsePreview::Complex sum=0.;for(unsigned n=0;n<fir.taps[j].size();++n)sum+=fir.taps[j][n]*std::polar(1.,-2.*linearPi*1000.*(double(n)-fir.delay)/fs);check(std::abs(sum-m[j])<1e-10,"FIR DFT");}}
        }
    }
    for(unsigned sh=0;sh<10;++sh){FixedEQConfiguration c;auto& b=c.eq.audio.slots[0];b.enabled=true;b.shape=static_cast<SlotShape>(sh);b.gainDb=6.;EQResponsePreview p;check(p.prepare(48000,2,c),"all shapes");for(double f:{0.,20.,1000.,10000.,24000.}){EQResponsePreview::Matrix m;check(p.matrix(f,m),"finite response");if(sh==9)check(std::abs(std::abs(m[0])-1.)<1e-9,"allpass unity");}}
}
void feed(AutomaticEQBridge& e,unsigned samples){for(unsigned off=0;off<samples;off+=64){float l[64],r[64];auto n=std::min(64u,samples-off);for(unsigned i=0;i<n;++i)l[i]=r[i]=.2f*float(std::sin(2.*linearPi*1875.*(off+i)/48000.));float* p[]{l,r};check(e.process(p,2,n),"process");}}
void telemetryTests(){AutomaticEQBridge e;FixedEQConfiguration c;auto& b=c.eq.audio.slots[0];b.enabled=true;b.hz=1875.;auto& d=c.eq.dynamics[0];d.enabled=true;d.detector.hz=1875.;d.detector.thresholdDb=-40.;d.detector.rangeDb=-12.;d.detector.attackMs=1.;
    check(e.prepare(48000,2,4096,c),"prepare dynamic");EQDisplaySnapshot s;check(e.tryReadDisplay(s)&&s.bankRevision==1&&s.sampleClock==0,"initial snapshot");check(!e.tryReadDisplay(s),"not duplicated");feed(e,16000);check(e.tryReadDisplay(s)&&s.dynamic[0].active&&s.dynamic[0].detector.gainDb<-6.&&s.spectral.bins==0,"actual gain");check(s.sampleClock==16000&&s.latency==4096,"clock");
    c.eq.dynamics[0].enabled=false;c.spectralEnabled=true;c.spectral[0].enabled=true;c.spectral[0].dynamics.lowHz=1000.;c.spectral[0].dynamics.highHz=3000.;check(e.submit(c)==AutomaticEQBridge::Submit::structural,"structural");feed(e,3200);check(e.tryReadDisplay(s)&&s.bankRevision==1&&s.targetRevision==2,"transition tagged");feed(e,32000);check(e.tryReadDisplay(s)&&s.bankRevision==2&&s.targetRevision==0&&!s.dynamic[0].active,"new bank tagged");check(s.spectral.frames>0&&s.spectral.bins==1025&&s.spectral.channels==2&&s.spectral.bandPeak[0]>3.,"spectral telemetry");for(unsigned k=0;k<s.spectral.bins;++k)check(s.spectral.attenuation[0][k]==s.spectral.attenuation[1][k],"linked stereo");e.reset();check(e.tryReadDisplay(s)&&s.spectral.frames==0&&s.spectral.bandPeak[0]==0.,"reset telemetry");}
void concurrent(){EQDisplayMailbox m;std::atomic<bool> done{false};std::thread t([&]{for(unsigned i=1;i<=2000;++i)m.publish([&](EQDisplaySnapshot& s){s.sampleClock=i;s.bankRevision=i;s.spectral.attenuation[0].fill(float(i));});done.store(true,std::memory_order_release);});EQDisplaySnapshot s;std::uint64_t last=0;unsigned reads=0;do{if(m.tryRead(s)){check(s.sampleClock>last&&s.bankRevision==s.sampleClock,"revision coherence");for(float x:s.spectral.attenuation[0])check(x==float(s.sampleClock),"payload coherence");last=s.sampleClock;++reads;}}while(!done.load(std::memory_order_acquire));t.join();if(m.tryRead(s))last=s.sampleClock;check(last==2000,"latest publication");std::cout<<"snapshots read="<<reads<<'\n';}
void concurrentBridge(){
    AutomaticEQBridge e;FixedEQConfiguration c;c.eq.audio.slots[0].enabled=true;check(e.prepare(48000,2,0,c),"concurrent bridge prepare");
    std::atomic<bool> done{false},audioDone{false},ok{true};unsigned reads=0;
    std::thread ui([&]{EQDisplaySnapshot s;std::uint64_t clock=0;do{if(e.tryReadDisplay(s)){if(s.sampleClock<clock||s.channels!=2||s.bankRevision!=1||s.spectral.bins!=0||s.latency!=0)ok.store(false);clock=s.sampleClock;++reads;}else std::this_thread::yield();}while(!audioDone.load(std::memory_order_acquire));});
    std::thread control([&]{for(unsigned i=0;i<1000;++i){c.eq.audio.slots[0].gainDb=-double(1+i%24);if(e.submit(c)!=AutomaticEQBridge::Submit::staticIncremental)ok.store(false);}done.store(true,std::memory_order_release);});
    unsigned n=0;do{float l[64]{},r[64]{};float* p[]{l,r};check(e.process(p,2,64),"concurrent bridge audio");++n;}while(n<1000||!done.load(std::memory_order_acquire));control.join();audioDone.store(true,std::memory_order_release);ui.join();check(ok.load()&&reads>0,"three-owner snapshot");std::cout<<"bridge callbacks="<<n<<" UI reads="<<reads<<'\n';
}
int main(int argc,char**){if(argc==1){responseTests();telemetryTests();}concurrent();concurrentBridge();std::cout<<"PASS checks="<<checks<<'\n';}
