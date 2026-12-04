#include "Source/DSP/EQ/MatchCaptureBridge.h"
#include <iostream>
#include <numeric>
#include <thread>
#include <cstdlib>
using B=synthcat::eq::match::CaptureBridge;
int main(){unsigned checks=0; auto check=[&](bool ok){++checks;if(!ok){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
  B b;B::Snapshot s;check(!b.request(B::Slot::source,B::Input::main,1));check(b.prepare(fs));
  std::array<float,256> l{},r{},a{};const double hz=std::round(1000*8192/fs)*fs/8192;
  auto take=[&](B::Slot slot,B::Input input){auto t=b.request(slot,input,1);check(t!=0);b.service();b.readSnapshot(s);check(s.takes[unsigned(slot)].status==B::Status::waiting);b.audio(l.data(),r.data(),a.data(),nullptr,256,false,false,0);b.service();b.readSnapshot(s);check(s.takes[unsigned(slot)].status==B::Status::waiting);const auto n=std::uint64_t(std::ceil(fs/8192))*8192;
   for(std::uint64_t i=0;i<n;i+=256){for(unsigned j=0;j<256;++j){l[j]=float(.5*std::sin(2*3.14159265358979323846*hz*(i+j)/fs));r[j]=-l[j];a[j]=.5f*l[j];}b.audio(l.data(),r.data(),a.data(),nullptr,256,false,true,std::int64_t(i));b.service();}
   b.readSnapshot(s);check(s.command==t);check(s.takes[unsigned(slot)].token==t);check(s.takes[unsigned(slot)].status==B::Status::complete);check(!b.requested());check(s.takes[unsigned(slot)].seconds>=1);};
  take(B::Slot::source,B::Input::main);auto source=s.takes[0];check(std::abs(std::accumulate(source.power.begin(),source.power.end(),0.)-.125)<1e-8);take(B::Slot::reference,B::Input::auxiliary);check(s.takes[0].power==source.power);check(std::abs(std::accumulate(s.takes[1].power.begin(),s.takes[1].power.end(),0.)-.03125)<1e-8);
  check(b.request(B::Slot::reference,B::Input::auxiliary,1)!=0);b.audio(l.data(),r.data(),nullptr,nullptr,256);b.service();b.readSnapshot(s);check(s.takes[1].status==B::Status::invalid);check(s.takes[0].power==source.power);
  check(b.request(B::Slot::reference,B::Input::main,1)!=0);b.audio(l.data(),r.data(),nullptr,nullptr,256,false,true,0);b.audio(l.data(),r.data(),nullptr,nullptr,256,false,true,257);b.service();b.readSnapshot(s);check(s.takes[1].status==B::Status::invalid);
  check(b.request(B::Slot::reference,B::Input::main,1)!=0);b.audio(l.data(),r.data(),nullptr,nullptr,256);b.service();b.cancel();b.service();b.readSnapshot(s);check(s.takes[1].status==B::Status::invalid);check(s.takes[0].power==source.power);
  check(b.request(B::Slot::reference,B::Input::main,1)!=0);b.audio(l.data(),r.data(),nullptr,nullptr,256,true);b.service();b.readSnapshot(s);check(s.takes[1].status==B::Status::invalid);
  check(b.request(B::Slot::reference,B::Input::main,1)!=0);b.audio(l.data(),r.data(),nullptr,nullptr,256);b.audio(l.data(),r.data(),nullptr,nullptr,256,false,false);b.service();b.readSnapshot(s);check(s.takes[1].status==B::Status::invalid);
  check(b.request(B::Slot::reference,B::Input::main,60)!=0);for(unsigned i=0;i<257;++i)b.audio(l.data(),r.data(),nullptr,nullptr,256);b.service();b.readSnapshot(s);check(s.takes[1].status==B::Status::invalid);
  b.disable();b.reset();b.readSnapshot(s);check(!b.requested());check(s.takes[0].status==B::Status::idle);check(!b.request(B::Slot::source,B::Input::main,1));
 }
 // SPSC producer/consumer and snapshot reader concurrently; throttle to avoid deliberate overflow.
 B b;check(b.prepare(48000));const auto t=b.request(B::Slot::source,B::Input::main,1);std::atomic<bool> done{false};std::thread worker([&]{while(!done.load()){b.service();std::this_thread::yield();}for(int i=0;i<50;++i)b.service();});
 std::thread producer([&]{std::array<float,256> x{};for(unsigned i=0;i<192;++i){for(unsigned j=0;j<256;++j)x[j]=float(.5*std::sin(2*3.14159265358979323846*1000*(i*256+j)/48000));b.audio(x.data(),nullptr,nullptr,nullptr,256);std::this_thread::yield();}done=true;});
 B::Snapshot s;while(!done.load()){b.readSnapshot(s);std::this_thread::yield();}producer.join();worker.join();b.readSnapshot(s);check(s.takes[0].token==t);check(s.takes[0].status==B::Status::complete);check(std::abs(std::accumulate(s.takes[0].power.begin(),s.takes[0].power.end(),0.)-.125)<1e-6);std::cout<<checks<<" checks PASS\n";
}
