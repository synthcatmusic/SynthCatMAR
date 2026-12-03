#include "Source/GUI/Modules/EQSpectrumModel.h"
#include <array>
#include <iostream>
#include <memory>
#include <thread>
#include <cstdlib>
using namespace synthcat;
static unsigned checks=0;
static void check(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<'\n';std::abort();}}
constexpr unsigned N=eq::EQProgrammeFrame::size;
static void lifecycle(){
 for(unsigned delay:{0u,1u,333u,4096u,20992u})for(unsigned ch:{1u,2u}){
  auto cap=std::make_unique<eq::EQProgrammeCapture>();cap->setEnabled(false);check(cap->prepare(48000,ch,delay));
  std::array<std::array<float,256>,2>x{};float* p[]{x[0].data(),x[1].data()};eq::EQProgrammeFrame f;
  for(unsigned i=0;i<100;++i)check(!cap->before(p,ch,256));check(!cap->read(f));const auto disabledEpoch=cap->epoch();
  cap->setEnabled(true);const auto token=cap->token();check(token&1u);check(!cap->read(f));
  auto feed=[&](unsigned total,float val){unsigned seen=0;for(unsigned i=0;i<total;){int count=std::min(256u,total-i);for(unsigned c=0;c<ch;++c)std::fill_n(p[c],count,val);check(cap->before(p,ch,count));for(unsigned c=0;c<ch;++c)for(int j=0;j<count;++j)p[c][j]=(i+unsigned(j)>=delay)?val*.5f:0.f;check(cap->after(p,ch,count));i+=count;if(cap->read(f)){++seen;check(f.captureToken==cap->token());check(f.epoch==cap->epoch());for(unsigned c=0;c<ch;++c)for(unsigned j=0;j<N;++j){check(f.input[c][j]==val);check(f.output[c][j]==val*.5f);}}}return seen;};
  check(feed(delay+N-1,.25f)==0); // never publishes a partially warm window
  check(cap->before(p,ch,1));for(unsigned c=0;c<ch;++c)p[c][0]=.125f;check(cap->after(p,ch,1));check(cap->read(f));check(f.endSample==delay+N);check(f.captureToken==token);check(f.epoch!=disabledEpoch);
  // Leave an unread full frame, toggle twice without audio in between.
  for(unsigned i=0;i<N/256;++i){check(cap->before(p,ch,256));check(cap->after(p,ch,256));}
  cap->setEnabled(false);check(!cap->read(f));cap->setEnabled(true);check(cap->token()!=token);check(!cap->read(f));check(feed(delay+N,.75f)==1);
  // Toggle after before(), then finish audio block. Old frame cannot escape.
  check(cap->before(p,ch,256));cap->setEnabled(false);check(cap->after(p,ch,256));check(!cap->read(f));check(!cap->before(p,ch,256));
  cap->setEnabled(true);check(feed(delay+N,.5f)==1);cap->reset();check(!cap->read(f));
 }
}
static void smoothing(){gui::EQSpectrumModel m;eq::EQProgrammeFrame f;f.channels=1;f.rate=48000;f.epoch=1;f.endSample=N;f.captureToken=1;for(unsigned i=0;i<N;++i)f.input[0][i]=.5f*std::sin(6.283185307179586*128*i/N);gui::EQSpectrumResult r;check(m.analyse(f,r));check(r.captureToken==1);f.captureToken=3;f.input[0].fill(0);check(m.analyse(f,r));check(r.captureToken==3);for(float d:r.input)check(std::abs(d+160)<.001);}
static void concurrent(){auto cap=std::make_unique<eq::EQProgrammeCapture>();check(cap->prepare(48000,2,0));std::atomic<bool> done{false};std::thread audio([&]{std::array<std::array<float,512>,2>x{};float* p[]{x[0].data(),x[1].data()};for(unsigned b=0;b<30000;++b){for(unsigned i=0;i<512;++i){p[0][i]=float(b);p[1][i]=-float(b);}if(cap->before(p,2,512)&&!cap->after(p,2,512))std::abort();if(b%8==0)std::this_thread::yield();}done=true;});eq::EQProgrammeFrame f;unsigned seen=0,toggles=0;while(!done){if(toggles<1000){cap->setEnabled(false);check(!cap->read(f));cap->setEnabled(true);++toggles;}if(cap->read(f)){++seen;check(f.captureToken==cap->token());for(unsigned i=0;i<N;++i){check(f.input[0][i]==f.output[0][i]);check(f.input[1][i]==-f.input[0][i]);}}else std::this_thread::yield();}audio.join();check(toggles>0);check(seen>0);std::cout<<"toggles="<<toggles<<" frames="<<seen<<'\n';}
int main(int argc,char**){if(argc==1){lifecycle();smoothing();}concurrent();std::cout<<"PASS "<<checks<<" checks\n";}
