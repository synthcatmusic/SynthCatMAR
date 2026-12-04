#include "BlockReplayHandoff.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>
using namespace synthcat::eq;
using namespace synthcat::eq::research;
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
using J=BlockReplayJournal<48,64,256>;
double sig(std::size_t l,std::uint64_t n){return .12*std::sin(double(n)*(.001+.0001*l));}
int main(){
 auto j=std::make_unique<J>();BlockReplayAdapter<J> a(*j);BlockGroupMailbox<48> mailbox;
 std::array<Coeff,48> coeff{};std::array<Section,48> oracle{};
 for(unsigned l=0;l<48;++l){ck(design(48000.,{Shape::bell,10.+100.*l,12.,30.,1.},coeff[l]));ck(oracle[l].set(coeff[l]));}
 std::uint64_t sample=0;std::size_t dropped=0;
 auto append=[&](unsigned n){std::array<std::array<double,1025>,48> input{};std::array<const double*,48> ptr{};ck(n<=1025);for(unsigned l=0;l<48;++l){ptr[l]=input[l].data();for(unsigned i=0;i<n;++i){input[l][i]=sig(l,sample+i);oracle[l].process(input[l][i]);}}ck(a.append(ptr.data(),n,dropped)&&dropped==0);sample+=n;ck(j->clock()==sample/64);};
 for(unsigned n:{1u,17u,63u,257u,1025u,3u,512u,7u,255u})append(n);
 if(!a.atBoundary())append(unsigned(a.framesToBoundary()));
 ck(a.atBoundary());J::Window w;ck(j->window(256,w)&&w.first==0);std::atomic<bool> ok{false};
 std::thread worker([&]{BlockReplayGroup<48> g;ok=buildBlockGroup(*j,w,coeff,1,g)&&mailbox.push(g)&&!mailbox.push(g);});
 append(257);worker.join();ck(ok);BlockReplayGroup<48> g;ck(mailbox.pop(g)&&!mailbox.pop(g));std::size_t work=99;
 ck(catchUpAtBoundary(*j,a,g,1,96,work)==CatchUp::pending&&work==0);append(unsigned(a.framesToBoundary()));
 unsigned calls=0;for(;;){auto r=catchUpAtBoundary(*j,a,g,1,96,work);ck(work<=96);++calls;if(r==CatchUp::ready)break;ck(r==CatchUp::pending&&calls<16);append(17);append(47);}
 ck(a.atBoundary());for(auto n:g.next)ck(n==j->clock());
 for(unsigned l=0;l<48;++l)for(unsigned i=0;i<257;++i){double x=sig(l,sample+i);ck(g.sections[l].process(x)==oracle[l].process(x));}
 ck(catchUpAtBoundary(*j,a,g,2,96,work)==CatchUp::stale&&work==0);
 ck(j->window(256,w));ck(buildBlockGroup(*j,w,coeff,2,g));append(5);a.reset();ck(a.atBoundary());ck(catchUpAtBoundary(*j,a,g,2,96,work)==CatchUp::stale);ck(!buildBlockGroup(*j,w,coeff,2,g));
 ck(j->window(256,w)&&w.first==w.last);ck(a.append(nullptr,0,dropped)&&!a.append(nullptr,1,dropped));
 // Concurrent complete group handoff: no lost/torn publications on retry.
 BlockGroupMailbox<48> m;std::atomic<bool> producerOK{true};constexpr unsigned rounds=4000;
 std::thread producer([&]{for(unsigned i=1;i<=rounds;++i){BlockReplayGroup<48> x;x.valid=true;x.revision=i;x.generation=2;x.next.fill(i*3);for(unsigned l=0;l<48;++l){if(!x.sections[l].set(coeff[l]))producerOK=false;x.sections[l].process(sig(l,i));}while(!m.push(x))std::this_thread::yield();}});
 for(unsigned i=1;i<=rounds;++i){BlockReplayGroup<48> x;while(!m.pop(x))std::this_thread::yield();ck(x.valid&&x.revision==i&&x.generation==2);for(unsigned l=0;l<48;++l){ck(x.next[l]==i*3);Section ref;ck(ref.set(coeff[l]));ref.process(sig(l,i));ck(ref.process(.03)==x.sections[l].process(.03));}}
 producer.join();ck(producerOK);ck(!m.pop(g));
 std::cout<<checks<<" checks passed; catch-up calls "<<calls<<'\n';
}
