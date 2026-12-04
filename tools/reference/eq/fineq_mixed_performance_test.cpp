#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include "Source/GUI/Modules/FineQEffectiveResponse.h"
#include "Source/GUI/Modules/FineQRenderProfiler.h"
#include <cstdlib>
#include <iostream>
#include <memory>
using namespace synthcat;
using namespace synthcat::gui;
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 using namespace eq;
 using Clock=std::chrono::steady_clock;
 constexpr double fs=48000.;constexpr unsigned n=257;
 for(unsigned fftChoice:{1u,3u}){
    AutomaticHostControls raw;raw.budgetChoice=2;raw.fixed.global[spectralFFT]=float(fftChoice);raw.fixed.global[spectralOverlap]=1.f;
    for(unsigned i=0;i<slotCount;++i){auto& b=raw.fixed.base.bands[i];b[enabled]=1.f;b[hz]=float(40.*std::pow(300.,double(i)/(slotCount-1)));b[q]=1.f;b[gain]=i%2?3.f:-3.f;b[range]=-6.f;b[attack]=10.f+i;b[dynamic]=i%3==1?1.f:0.f;raw.fixed.nodeModes[i]=i%3==2?1.f:0.f;}
    auto c=std::make_unique<AutomaticEQHostController>();ck(c->prepare(fs,2,raw),"mixed prepare");ck(c->latencySamples()==12000,"fixed latency");c->selectSpectralDetail(2);
    FixedEQConfiguration cfg;ck(decodeUnifiedHostControls(raw.fixed,fs,2,cfg),"decode");
    const auto base=buildEQGraph({cfg,fs,2,1});ck(base.valid,"base graph");
    for(unsigned i=0;i<slotCount;++i)ck(base.enabled[i]&&base.dynamic[i]==(i%3==1),"band types");
    TimingWindow audio,preview;unsigned clock=0;
    auto snap=std::make_unique<EQDisplaySnapshot>();
    for(unsigned block=0;block<480;++block){float l[n],r[n];float* ptr[]{l,r};
        for(unsigned i=0;i<n;++i){double t=double(clock++)/fs;l[i]=float(.2*std::sin(6.283185307179586*750*t)+.1*std::sin(6.283185307179586*6000*t));r[i]=float(.2*std::cos(6.283185307179586*900*t));}
        auto start=Clock::now();ck(c->processFloat(ptr,2,n,[](int,unsigned)noexcept{return KeyPair{};}),"audio");const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();if(block>=240)audio.add(ms);
        for(unsigned i=0;i<n;++i)ck(std::isfinite(l[i])&&std::isfinite(r[i]),"finite audio");
        if(block<240||block%4!=0)continue;
        if(!c->tryReadDisplay(*snap))continue;
        ck(snap->spectral.frames>0&&snap->spectral.bins==cfg.fft/2+1&&snap->targetRevision==0,"completed spectral frame");
        for(unsigned i=0;i<slotCount;++i)ck(snap->dynamic[i].active==(i%3==1)&&snap->spectralNodeActive[i]==(i%3==2),"mixed telemetry");
        EffectiveRequest req;req.config=cfg;req.snapshot=*snap;req.left=base.left;req.right=base.right;req.generation=1;
        start=Clock::now();const auto result=buildEffectiveResponse(req);preview.add(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
        ck(result.valid&&result.count>=321&&result.count<=result.capacity&&result.sampleClock==snap->sampleClock,"effective response");
        for(unsigned i=0;i<result.count;++i)ck(std::isfinite(result.points[i].left)&&std::isfinite(result.points[i].right)&&(i==0||result.points[i].x>=result.points[i-1].x),"finite monotonic curve");
    }
    auto a=audio.summary(),v=preview.summary();ck(v.count>=20,"enough fresh snapshots");std::cout<<"FFT="<<cfg.fft<<" 24 bands (8 static / 8 dynamic / 8 spectral) audio mean/p95/p99/max ms="<<a.meanMs<<'/'<<a.p95Ms<<'/'<<a.p99Ms<<'/'<<a.maxMs<<" preview mean/p95/p99/max ms="<<v.meanMs<<'/'<<v.p95Ms<<'/'<<v.p99Ms<<'/'<<v.maxMs<<" n="<<a.count<<'/'<<v.count<<'\n';
 }
 std::cout<<checks<<" checks passed\n";
}
