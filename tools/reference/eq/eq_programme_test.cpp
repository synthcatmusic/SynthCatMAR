#include "Source/GUI/Modules/EQSpectrumModel.h"
#include "Source/DSP/EQ/AutomaticEQBridge.h"
#include <iostream>
#include <cstdlib>
#include <chrono>
#include <memory>
#include <limits>
using namespace synthcat;
static unsigned long long checks=0;
static void check(bool b){++checks;if(!b){std::cerr<<"failure at check "<<checks<<'\n';std::abort();}}
static constexpr unsigned N=eq::EQProgrammeFrame::size;
static float sample(std::uint64_t t,unsigned c){return float(int((t*13+c*5)%251)-125)/128.f;}
static void alignment(){for(double sr:{8000.,44100.,48000.,96000.,192000.,384000.})for(unsigned ch:{1u,2u})for(unsigned delay:{0u,1u,333u,4096u,20992u}){
 auto cap=std::make_unique<eq::EQProgrammeCapture>();check(cap->prepare(sr,ch,delay));std::array<std::array<float,2048>,2> x{};float* p[]{x[0].data(),x[1].data()};std::uint64_t t=0,last=0;unsigned frames=0;const unsigned period=std::max(N,unsigned(std::ceil(sr/30.)));
 while(t<delay+4*period+N){const int count=int(std::min<std::uint64_t>(1+(t*17+121)%2048,delay+4*period+N-t));for(unsigned c=0;c<ch;++c)for(int i=0;i<count;++i)p[c][i]=sample(t+i,c);check(cap->before(p,ch,count));for(unsigned c=0;c<ch;++c)for(int i=0;i<count;++i)p[c][i]=t+i>=delay?.5f*sample(t+i-delay,c):0.f;check(cap->after(p,ch,count));t+=count;eq::EQProgrammeFrame f;if(cap->read(f)){check(f.rate==sr&&f.channels==ch&&f.epoch==cap->epoch());check(f.endSample>=delay+N&&f.endSample<=t);if(last)check(f.endSample-last==period);last=f.endSample;++frames;for(unsigned c=0;c<ch;++c)for(unsigned i=0;i<N;++i){const auto want=sample(f.endSample-N+i-delay,c);check(f.input[c][i]==want);check(f.output[c][i]==.5f*want);}}}
 check(frames>=4);const auto e=cap->epoch();cap->reset();check(cap->epoch()!=e);eq::EQProgrammeFrame f;check(!cap->read(f));}
}
static void spectrum(){for(unsigned ch:{1u,2u})for(double sr:{8000.,48000.,96000.,384000.}){gui::EQSpectrumModel model;eq::EQProgrammeFrame f;f.channels=ch;f.rate=sr;f.epoch=1;f.endSample=N;for(unsigned c=0;c<ch;++c)for(unsigned i=0;i<N;++i){f.input[c][i]=float((c?-1.:1.)*.5*std::sin(2*3.141592653589793*128*i/N));f.output[c][i]=f.input[c][i]*.25f;}
 gui::EQSpectrumResult r;check(model.analyse(f,r));const auto a=*std::max_element(r.input.begin(),r.input.end()),b=*std::max_element(r.output.begin(),r.output.end());check(std::abs(a+6.0206)<.15);check(std::abs(b-a+12.0412)<.01);check(!model.analyse(f,r));
 f.endSample+=N;for(auto& x:f.output)x.fill(0);check(model.analyse(f,r));const auto sm=*std::max_element(r.output.begin(),r.output.end());check(std::abs(sm-(b-10/std::log(10.)*(N/sr)/.15))<.02);
 ++f.epoch;f.endSample=N;check(model.analyse(f,r));for(float db:r.output)check(std::abs(db+160)<.001);for(auto& x:f.input)x.fill(std::numeric_limits<float>::quiet_NaN());++f.epoch;check(model.analyse(f,r));for(float db:r.input)check(std::abs(db+160)<.001);
 }}
static void realBridge(){for(auto mode:{eq::HostEQMode::minimum,eq::HostEQMode::analogExperimental,eq::HostEQMode::linear})for(bool spectral:{false,true})for(unsigned ch:{1u,2u}){
    eq::FixedEQConfiguration c;c.mode=mode;c.spectralEnabled=spectral;c.resolution=eq::LinearResolution::low;
    auto e=std::make_unique<eq::AutomaticEQBridge>();auto cap=std::make_unique<eq::EQProgrammeCapture>();check(e->prepare(48000,ch,4096,c));check(cap->prepare(48000,ch,e->latencySamples()));
    std::array<std::array<float,257>,2> x{};float* p[]{x[0].data(),x[1].data()};unsigned seen=0;for(unsigned b=0;b<90;++b){for(unsigned lane=0;lane<ch;++lane)for(unsigned i=0;i<257;++i)p[lane][i]=sample(b*257+i,lane)*.5f;
       check(cap->before(p,ch,257));check(e->process(p,ch,257));check(cap->after(p,ch,257));eq::EQProgrammeFrame f;if(cap->read(f)){++seen;for(unsigned lane=0;lane<ch;++lane)for(unsigned i=0;i<N;++i)check(std::abs(f.input[lane][i]-f.output[lane][i])<2e-6f);}}
    check(seen>=4);
}}
static void concurrent(){auto cap=std::make_unique<eq::EQProgrammeCapture>();check(cap->prepare(48000,2,0));std::atomic<bool> done{false};std::thread audio([&]{std::array<std::array<float,512>,2> x{};float* p[]{x[0].data(),x[1].data()};for(unsigned b=0;b<16000;++b){if(b==8000)cap->reset();for(unsigned i=0;i<512;++i){p[0][i]=float(b);p[1][i]=-float(b);}if(!cap->before(p,2,512)||!cap->after(p,2,512))std::abort();if(b%8==0)std::this_thread::yield();}done.store(true,std::memory_order_release);});unsigned seen=0;do{eq::EQProgrammeFrame f;if(cap->read(f)){++seen;for(unsigned i=0;i<N;++i){check(f.input[0][i]==f.output[0][i]);check(f.input[1][i]==-f.input[0][i]);}}else std::this_thread::yield();}while(!done.load(std::memory_order_acquire));audio.join();check(seen>0);std::cout<<"concurrent frames read: "<<seen<<'\n';}
static void worker(){gui::EQSpectrumWorker w;eq::EQProgrammeFrame f;f.channels=1;f.rate=48000;f.epoch=1;for(unsigned i=1;i<=128;++i){f.endSample=std::uint64_t(i)*N;w.request(f);}gui::EQSpectrumResult r;const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);bool seen=false;while(std::chrono::steady_clock::now()<deadline){if(w.read(r)&&r.endSample==f.endSample){seen=true;break;}std::this_thread::sleep_for(std::chrono::milliseconds(1));}check(seen);}
int main(int argc,char**){if(argc==1){alignment();spectrum();realBridge();}concurrent();worker();std::cout<<"PASS "<<checks<<" checks\n";}
