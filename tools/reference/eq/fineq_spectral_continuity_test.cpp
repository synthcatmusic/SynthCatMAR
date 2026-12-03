#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <vector>
using namespace synthcat::eq;
using Clock=std::chrono::steady_clock;
namespace {
unsigned long long checks=0;
void check(bool v,const char* why){++checks;if(!v){std::cerr<<"FAIL "<<why<<" check "<<checks<<'\n';std::exit(1);}}
constexpr double tau=6.2831853071795864769;
float tone(unsigned i,double fs,unsigned c){const double t=i/fs;return float(.15*std::sin(tau*750*t)+.12*std::sin(tau*(c?9000:6000)*t));}
KeyPair key(unsigned i,double fs){const double t=i/fs;const double a=.2*std::sin(tau*1500*t),b=.15*std::cos(tau*3000*t);return {{a,b,2},(i/8192)%2?KeySample{b,a,2}:KeySample{}};}
AutomaticHostControls makeConfig(unsigned fft,unsigned overlap,bool hetero){AutomaticHostControls c;c.budgetChoice=2;c.fixed.global[spectralFFT]=float(fft);c.fixed.global[spectralOverlap]=float(overlap);for(unsigned i=0;i<24;++i){auto& b=c.fixed.base.bands[i];b[enabled]=1;b[hz]=float(150.*std::pow(50.,double(i)/24.));b[q]=.8f+.05f*i;b[range]=hetero?-float(6+i%10):-12.f;b[ratio]=hetero?2.f+.5f*i:4.f;b[source]=hetero?float(i%3):0.f;b[attack]=10+i;b[release]=60+i;c.fixed.nodeModes[i]=1;}return c;}
struct Timing {double mean=0.,p99=0.,max=0.;};
template<class Engine> Timing feed(Engine& c,unsigned& cursor,unsigned total,double fs,unsigned ch,unsigned partition,std::vector<float>* capture=nullptr){std::vector<double> timings;timings.reserve((total+partition-1)/partition);std::vector<float> l(partition),r(partition);std::vector<KeyPair> keys(partition);double elapsed=0.;for(unsigned off=0;off<total;){const unsigned n=std::min(partition,total-off);for(unsigned j=0;j<n;++j){l[j]=tone(cursor+j,fs,0);r[j]=tone(cursor+j,fs,1);keys[j]=key(cursor+j,fs);}float* ptr[]{l.data(),r.data()};const auto start=Clock::now();const bool ok=c.processFloat(ptr,int(ch),int(n),[&](int i,unsigned)noexcept{return keys[unsigned(i)];});const auto sec=std::chrono::duration<double>(Clock::now()-start).count();elapsed+=sec;timings.push_back(sec*fs/n);check(ok,"process");for(unsigned j=0;j<n;++j){check(std::isfinite(l[j])&&(ch==1||std::isfinite(r[j])),"finite output");if(capture){capture->push_back(l[j]);if(ch==2)capture->push_back(r[j]);}}cursor+=n;off+=n;}std::sort(timings.begin(),timings.end());return {100*elapsed*fs/total,100*timings[std::min(timings.size()-1,timings.size()*99/100)],100*timings.back()};}
void print(Timing t){std::cout<<t.mean<<' '<<t.p99<<' '<<t.max;}
}
int main(){std::cout<<std::fixed<<std::setprecision(3);
 for(double fs:{48000.,96000.,192000.})for(bool hetero:{false,true}){
    const unsigned fft=fs==48000.?1u:3u,overlap=fs==48000.?1u:2u;
    auto raw=makeConfig(fft,overlap,hetero);auto next=raw;next.fixed.base.bands[7][range]=-3.f;
    FixedEQConfiguration oldCfg,newCfg;check(decodeUnifiedHostControls(raw.fixed,fs,2,oldCfg),"old config");check(decodeUnifiedHostControls(next.fixed,fs,2,newCfg),"new config");
    auto a=std::make_unique<AutomaticEQHostController>();auto b=std::make_unique<AutomaticEQBridge>();check(a->prepare(fs,2,raw),"incremental prepare");check(b->prepare(fs,2,12000,oldCfg),"structural prepare");
    unsigned ca=0,cb=0;const unsigned warm=24000+unsigned(fs*.1);feed(*a,ca,warm,fs,2,257);feed(*b,cb,warm,fs,2,257);
    a->observe(next);a->observe(next);check(a->acceptedRevision()==2&&a->requestedBank().revision==1,"incremental depth");check(b->submit(newCfg)==AutomaticEQBridge::Submit::structural,"forced structural depth");
    const unsigned duration=24000+unsigned(fs*.09)+257;auto inc=feed(*a,ca,duration,fs,2,257);auto structural=feed(*b,cb,duration,fs,2,257);
    auto display=std::make_unique<EQDisplaySnapshot>();check(a->tryReadDisplay(*display)&&display->incrementalRevision==1,"adopted depth");check(a->activeBank().revision==1&&b->activeBank().revision==2,"bank ownership");check(a->latencySamples()==12000&&b->latencySamples()==12000,"PDC");
    std::cout<<"paired "<<int(fs)<<' '<<(hetero?"heterogeneous":"shared")<<" inc ";print(inc);std::cout<<" structural ";print(structural);std::cout<<std::endl;
 }
 // Same sample-offset edits, different host partitions and intermittent external keys.
 for(double fs:{44100.,48000.,96000.,192000.})for(unsigned ch:{1u,2u}){
    auto raw=makeConfig(1,1,true);for(unsigned i=8;i<24;++i){raw.fixed.nodeModes[i]=0;raw.fixed.base.bands[i][enabled]=0;}
    auto a=std::make_unique<AutomaticEQHostController>(),b=std::make_unique<AutomaticEQHostController>();check(a->prepare(fs,ch,raw)&&b->prepare(fs,ch,raw),"partition prepare");unsigned ca=0,cb=0;
    std::vector<float> outA,outB;outA.reserve(100000*ch);outB.reserve(100000*ch);
    feed(*a,ca,24000,fs,ch,257,&outA);feed(*b,cb,24000,fs,ch,61,&outB);
    for(unsigned edit=0;edit<32;++edit){auto& band=raw.fixed.base.bands[edit%8];band[hz]=float(300+17*edit);band[q]=.5f+.04f*edit;band[range]=-float(2+edit%20);band[attack]=5+edit;band[release]=40+edit;a->observe(raw);a->observe(raw);b->observe(raw);b->observe(raw);check(a->acceptedRevision()==edit+2&&b->acceptedRevision()==edit+2,"rapid accept");check(a->requestedBank().revision==1&&b->requestedBank().revision==1,"rapid same bank");const unsigned count=137+edit*13;feed(*a,ca,count,fs,ch,257,&outA);feed(*b,cb,count,fs,ch,61,&outB);}
    feed(*a,ca,24000,fs,ch,257,&outA);feed(*b,cb,24000,fs,ch,61,&outB);check(outA.size()==outB.size(),"partition size");double maxError=0.;for(unsigned i=0;i<outA.size();++i){maxError=std::max(maxError,std::abs(double(outA[i])-outB[i]));check(outA[i]==outB[i],"partition exact audio");}auto d=std::make_unique<EQDisplaySnapshot>();check(a->tryReadDisplay(*d)&&d->incrementalRevision==32,"last edit adopted");check(a->latencySamples()==12000&&b->latencySamples()==12000,"rapid PDC");std::cout<<"rapid "<<int(fs)<<" channels="<<ch<<" samples="<<outA.size()<<" max_error="<<maxError<<std::endl;
 }
 // Audible convergence: a narrow node moves from one tone to the other.
 // Compare settled output with a separately prepared final configuration.
 {
    constexpr double fs=48000.;constexpr unsigned window=8192,settle=65536;
    AutomaticHostControls raw;raw.budgetChoice=2;auto& slot=raw.fixed.base.bands[0];slot[enabled]=1;slot[hz]=750;slot[q]=2;slot[range]=-18;slot[attack]=5;slot[release]=40;raw.fixed.nodeModes[0]=1;
    auto final=raw;final.fixed.base.bands[0][hz]=6000.;
    auto a=std::make_unique<AutomaticEQHostController>(),b=std::make_unique<AutomaticEQHostController>();check(a->prepare(fs,1,raw)&&b->prepare(fs,1,final),"convergence prepare");
    unsigned ca=0,cb=0;std::vector<float> prior,actual,reference;feed(*a,ca,settle,fs,1,257,&prior);feed(*b,cb,settle,fs,1,257);
    a->observe(final);a->observe(final);check(a->requestedBank().revision==1,"convergence incremental");
    feed(*a,ca,settle,fs,1,257,&actual);feed(*b,cb,settle,fs,1,257,&reference);
    auto amp=[&](const std::vector<float>& x,double hz){double real=0.,imag=0.;for(unsigned i=unsigned(x.size())-window;i<x.size();++i){const double phase=tau*hz*i/fs;real+=x[i]*std::cos(phase);imag+=x[i]*std::sin(phase);}return 2.*std::hypot(real,imag)/window;};
    const auto oldLow=amp(prior,750),oldHigh=amp(prior,6000),newLow=amp(actual,750),newHigh=amp(actual,6000);
    check(oldLow<.12&&oldHigh>.10&&newLow>.13&&newHigh<.10,"frequency-selective audible effect");
    double error=0.,maxStep=0.;for(unsigned i=settle-window;i<settle;++i){error=std::max(error,std::abs(double(actual[i])-reference[i]));check(std::abs(double(actual[i])-reference[i])<1e-5,"settled independent bank agreement");}
    float previous=prior.back();for(float sample:actual){maxStep=std::max(maxStep,std::abs(double(sample)-previous));previous=sample;}
    // Diagnostic only: a sample-to-sample step includes legitimate signal energy.
    std::cout<<std::setprecision(9)<<"convergence 750Hz "<<oldLow<<" -> "<<newLow<<" 6000Hz "<<oldHigh<<" -> "<<newHigh<<" max_error="<<error<<" max_sample_step="<<maxStep<<std::endl;
 }
 std::cout<<checks<<" checks passed\n";
}
