#include "BlockReplayHandoff.h"
#include "Source/DSP/EQ/BlockLiveSlotEngine.h"
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <memory>
using namespace synthcat::eq;
using namespace synthcat::eq::research;
namespace {
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
constexpr unsigned frames=64, past=96000, warm=2400, fade=960, tail=4800;
constexpr double fs=48000.,pi=3.14159265358979323846;
using J=BlockReplayJournal<2,frames,750>;
struct Pair {std::array<Section,2> s{};double process(double x){return s[1].process(s[0].process(x));}};
Pair make(const std::array<Coeff,2>& c){Pair p;for(unsigned i=0;i<2;++i)ck(p.s[i].set(c[i]));return p;}
struct Transition {
 Pair old{},target{};bool upstream=false;unsigned pre=0;
 double process(double x,unsigned i){const double t=i<pre?0.:std::min(1.,double(i-pre+1)/fade),w=t*t*(3.-2.*t);
  const double a=old.s[0].process(x);double u=a;
  if(upstream){const double b=target.s[0].process(x);u=t==1.?b:a+(b-a)*w;}
  const double y=old.s[1].process(u),z=target.s[1].process(u);return t==1.?z:y+(z-y)*w;
 }
};
struct Stats {double sum=0.,max=0.;unsigned n=0;void add(double x){sum+=x;max=std::max(max,x);++n;}};
}
int main(){
 auto j=std::make_unique<J>();std::array<std::array<Stats,3>,2> errors{};std::array<unsigned,2> worse{},better{};
 for(bool upstream:{false,true})for(double hz:{10.,100.,1000.})for(double q:{1.,30.})for(double gain:{-12.,12.})for(unsigned kind=0;kind<3;++kind){
  SlotConfiguration oldcfg,newcfg;for(unsigned k=0;k<2;++k){auto& b=oldcfg.slots[k];b.enabled=true;b.hz=k?hz:hz*1.1;b.q=q;b.gainDb=k?-gain:gain;}newcfg=oldcfg;
  if(upstream)newcfg.slots[0].gainDb=-gain;
  newcfg.slots[1].gainDb=gain;newcfg.slots[1].hz=hz*1.2;
  std::array<Coeff,2> oc{},nc{};for(unsigned k=0;k<2;++k){const auto& a=oldcfg.slots[k];const auto& b=newcfg.slots[k];ck(design(fs,{Shape::bell,a.hz,a.gainDb,a.q,1.},oc[k]));ck(design(fs,{Shape::bell,b.hz,b.gainDb,b.q,1.},nc[k]));}
  auto old=make(oc),ideal=make(nc);auto prod=std::make_unique<BlockSlotEngine>();ck(prod->configure(fs,1,oldcfg,true));j->reset();unsigned rng=12345;
  auto signal=[&](unsigned i){const double t=i/fs;rng=1664525u*rng+1013904223u;const double tone=.03*std::sin(2*pi*hz*t);if(kind==0)return tone;if(kind==1)return tone+.02*std::cos(2*pi*hz*1.1*t)+.02*(double(rng)/4294967295.-.5);return i<past-1200?tone:0.;};
  for(unsigned n=0;n<past/frames;++n){J::Block b{};for(unsigned i=0;i<frames;++i){const double x=signal(n*frames+i);b[0][i]=x;b[1][i]=old.s[0].process(x);const auto y=old.s[1].process(b[1][i]);ck(prod->process({x,0.}).left==y);ideal.process(x);}ck(j->push(b));}
  J::Window w;ck(j->window(750,w)&&w.last-w.first==750);BlockReplayGroup<2> seeded;ck(buildBlockGroup(*j,w,nc,1,seeded));std::size_t work=1;ck(catchUpBlockGroup(*j,seeded,1,4,work)==CatchUp::ready&&work==0);
  Pair reconstructed;reconstructed.s=seeded.sections;
  // Reference target state is warmed with the full target cascade. All paths
  // thereafter see identical externally supplied samples and blend per slot.
  Transition cold{old,make(nc),upstream,warm},replay{old,reconstructed,upstream,warm},fast{old,reconstructed,upstream,0},refWarm{old,ideal,upstream,warm},refFast{old,ideal,upstream,0};
  for(unsigned k=upstream?0u:1u;k<2;++k){PreparedStaticGainSlot p;ck(p.prepare(fs,1,newcfg.slots[k]));ck(prod->adoptPreparedGainSlot(k,p));}
  std::array<double,3> peaks{};
  for(unsigned i=0;i<warm+fade+tail;++i){double x=signal(past+i),a=cold.process(x,i),b=replay.process(x,i),d=fast.process(x,i),y=refWarm.process(x,i),z=refFast.process(x,i);ck(std::isfinite(a)&&std::isfinite(b)&&std::isfinite(d)&&std::isfinite(y)&&std::isfinite(z));ck(a==prod->process({x,0.}).left);peaks[0]=std::max(peaks[0],std::abs(a-y));peaks[1]=std::max(peaks[1],std::abs(b-y));peaks[2]=std::max(peaks[2],std::abs(d-z));}
  auto k=unsigned(upstream);for(unsigned i=0;i<3;++i)errors[k][i].add(peaks[i]);if(peaks[1]>peaks[0]+1e-12)++worse[k];if(peaks[1]+1e-12<peaks[0])++better[k];
 }
 std::cout<<std::setprecision(9);for(unsigned k=0;k<2;++k){std::cout<<(k?"both changed":"downstream only")<<" cases "<<errors[k][0].n<<" better/worse "<<better[k]<<'/'<<worse[k]<<'\n';for(unsigned i=0;i<3;++i)std::cout<<i<<" mean peak "<<errors[k][i].sum/errors[k][i].n<<" worst "<<errors[k][i].max<<'\n';}
 ck(errors[0][0].n==36&&errors[1][0].n==36);std::cout<<checks<<" checks passed\n";
}
