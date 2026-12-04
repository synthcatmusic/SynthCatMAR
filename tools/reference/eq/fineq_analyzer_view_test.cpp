#include "Source/GUI/Modules/FineQAnalyzerView.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat::gui;
using namespace synthcat::gui::fineq;
unsigned long long checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 for(int id=-1;id<=12;++id){auto v=analyzerView(id);ck((v.input||v.output)==(id>=2&&id<=10),"active selector");if(id>=2&&id<=10){ck(v.input==((id-2)%3!=1)&&v.output==((id-2)%3!=0),"channel selection");ck(unsigned(v.smoothing)==unsigned(id-2)/3,"smoothing choice");}}
 for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.})for(auto mode:{AnalyzerSmoothing::detail,AnalyzerSmoothing::soft,AnalyzerSmoothing::broad}){
    std::array<float,321> a{},b{},out{},shifted{};
    for(float level:{-160.f,-100.f,-20.f,0.f,12.f}){a.fill(level);ck(smoothAnalyzer(a,fs,mode,out),"flat");for(float x:out)ck(x==level,"flat preserved");}
    for(unsigned i=0;i<a.size();++i){a[i]=float(int((i*37)%120)-120);b[i]=a[i]+12.f;}
    const auto original=a;ck(smoothAnalyzer(a,fs,mode,out)&&smoothAnalyzer(b,fs,mode,shifted),"smooth");ck(a==original,"measurement unchanged");
    const auto rad=mode==AnalyzerSmoothing::detail?0u:unsigned(std::ceil((mode==AnalyzerSmoothing::soft?1./12.:1./3.)*320/std::log2(EQGraphScale(fs).topHz/10.)));
    for(unsigned i=0;i<a.size();++i){double power=0.,total=0.;const unsigned lo=i>rad?i-rad:0,hi=std::min(320u,i+rad);for(unsigned j=lo;j<=hi;++j){const auto w=rad+1-(j>i?j-i:i-j);power+=w*std::pow(10.,double(a[j])/10.);total+=w;}
      ck(std::abs(out[i]-10.*std::log10(power/total))<1.e-5,"independent power mean");ck(std::abs(shifted[i]-out[i]-12.f)<1.e-5,"level shift");}
    a.fill(-120.f);a[160]=0.f;ck(smoothAnalyzer(a,fs,mode,out),"peak");ck(out[160]<=0.f&&out[160]>=-120.f,"peak bound");for(unsigned k=1;k<=160;++k)ck(out[160-k]==out[160+k],"symmetry");
    for(double zoom:{1.,2.,4.,8.})for(double anchor:{0.,.5,1.}){Viewport v;ck(v.zoom(anchor,zoom),"zoom");auto trace=visibleCurve(out,v);ck(trace.valid&&trace.points[0].x==0.&&trace.points[trace.count-1].x==1.,"viewport endpoints");double prev=-1.;for(unsigned i=0;i<trace.count;++i){const auto p=trace.points[i];ck(p.x>=prev&&p.x<=1.,"monotonic");prev=p.x;ck(analyzerY(p.db)>=0.&&analyzerY(p.db)<=1.,"plot bound");}}
    const auto prior=out;a[0]=std::numeric_limits<float>::quiet_NaN();ck(!smoothAnalyzer(a,fs,mode,out)&&out==prior,"invalid atomic output");
 }
 EQSpectrumResult frame;frame.rate=48000.;frame.channels=2;frame.epoch=1;frame.captureToken=1;frame.endSample=2048;frame.input.fill(-6.f);frame.output.fill(-18.f);
 AnalyzerDisplay cache;ck(cache.update(frame,AnalyzerSmoothing::soft)&&cache.valid,"initial");ck(cache.result.input==frame.input&&cache.result.output==frame.output,"independent channels");
 frame.input[100]=0.f;ck(cache.update(frame,AnalyzerSmoothing::soft)&&cache.result.input[100]==-6.f,"same frame cached");ck(cache.update(frame,AnalyzerSmoothing::detail)&&cache.result.input==frame.input,"mode immediate");
 frame.endSample+=2048;frame.input.fill(-40.f);ck(cache.update(frame,AnalyzerSmoothing::soft)&&cache.result.input==frame.input,"fresh frame");
 frame.captureToken=3;frame.input.fill(-20.f);ck(cache.update(frame,AnalyzerSmoothing::soft)&&cache.result.input==frame.input,"capture token");cache.clear();ck(!cache.valid,"clear");ck(cache.update(frame,AnalyzerSmoothing::soft),"restore");
 ck(analyzerY(-100.)==1.&&analyzerY(-160.)==1.&&analyzerY(0.)==0.&&analyzerY(12.)==0.&&analyzerY(-50.)==.5,"fixed dBFS axis");
 AnalyzerMotion motion;frame.input.fill(-60.f);frame.output.fill(-20.f);frame.endSample+=2048;cache.update(frame,AnalyzerSmoothing::detail);
 motion.update(cache,1.);ck(motion.valid&&motion.result.input==frame.input,"initial snap");
 frame.endSample+=2048;frame.input.fill(-20.f);frame.output.fill(-60.f);cache.update(frame,AnalyzerSmoothing::detail);
 motion.update(cache,2.);ck(motion.result.input[0]==-60.f,"continuous start");
 motion.update(cache,2.+AnalyzerMotion::duration*.5);ck(std::abs(motion.result.input[0]+40.f)<.001f&&std::abs(motion.result.output[0]+40.f)<.001f,"midpoint");
 motion.update(cache,3.);ck(motion.result.input==frame.input&&motion.result.output==frame.output,"target reached");
 frame.captureToken++;frame.input.fill(-90.f);cache.update(frame,AnalyzerSmoothing::detail);motion.update(cache,4.);ck(motion.result.input==frame.input,"capture reset");
 cache.clear();motion.update(cache,5.);ck(!motion.valid,"invalid cleared");
 std::cout<<checks<<" checks passed\n";
}
