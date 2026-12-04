#include "DSP/EQ/MatchPowerCapture.h"
#include <iostream>
#include <numeric>
#include <cstdlib>
using Capture=synthcat::eq::match::PowerCapture<161>;
int main(){
 int checks=0;auto check=[&](bool ok){++checks;if(!ok){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.}){
  constexpr std::size_t n=8192; Capture a,b;Capture::Edges edges{};const double top=std::min(20000.,fs*.45);
  edges[0]=20;edges[161]=top;for(std::size_t i=1;i<161;++i)edges[i]=20*std::pow(top/20,(double(i)-.5)/160);
  check(a.prepare(fs,n,edges));check(b.prepare(fs,n,edges));check(a.start());check(b.start());
  std::vector<float> l(n),r(n);const auto k=std::size_t(1000*n/fs+.5);for(std::size_t i=0;i<n;++i){l[i]=float(.5*std::sin(2*3.14159265358979323846*k*i/n));r[i]=-l[i];}
  const auto frames=std::size_t(std::ceil(fs/n));
  for(std::size_t j=0;j<frames;++j){check(a.push(100+j*n,l.data(),nullptr,n));check(b.push(100+j*n,l.data(),r.data(),n/3));check(b.push(100+j*n+n/3,l.data()+n/3,r.data()+n/3,n-n/3));}
  Capture::Curve x{},y{};check(!a.read(x));check(a.finish());check(b.finish());check(a.read(x));check(b.read(y));check(x==y);check(std::abs(std::accumulate(x.begin(),x.end(),0.)-.125)<1e-8);check(a.seconds()>=1);check(a.frameCount()==frames);
  check(a.start());check(a.push(0,l.data(),nullptr,n));check(!a.push(n+1,l.data(),nullptr,n));check(a.status()==Capture::State::invalid);check(!a.read(x));check(a.start());check(!a.finish());check(a.start());l[0]=std::numeric_limits<float>::quiet_NaN();check(!a.push(0,l.data(),nullptr,n));a.cancel();check(!a.read(x));check(a.status()==Capture::State::idle);
  check(a.start());l[0]=0;check(!a.push(std::numeric_limits<std::uint64_t>::max(),l.data(),nullptr,1));
  check(a.start());check(!a.push(0,l.data(),nullptr,static_cast<std::size_t>(121*fs)));check(!a.read(x));
  auto bad=edges;bad[4]=bad[3];check(!a.prepare(fs,n,bad));check(!a.start());
 }
 std::cout<<checks<<" checks PASS\n";
}
