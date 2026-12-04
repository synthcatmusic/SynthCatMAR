#include "BlockStateReplay.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>
using namespace synthcat::eq;
using namespace synthcat::eq::research;
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
using J=BlockReplayJournal<48,64,256>;
J::Block signal(std::uint64_t n){J::Block b{};for(unsigned l=0;l<48;++l)for(unsigned i=0;i<64;++i)b[l][i]=.1*std::sin(double(n*64+i)*(.001+.0001*l));return b;}
int main(){
 auto j=std::make_unique<J>();std::array<Coeff,48> coeff{};std::array<Section,48> oracle{};
 for(unsigned l=0;l<48;++l){ck(design(48000.,{Shape::bell,10.+l*100.,12.,30.,1.},coeff[l]));ck(oracle[l].set(coeff[l]));}
 auto push=[&]{auto b=signal(j->clock());ck(j->push(b));for(unsigned l=0;l<48;++l)for(double x:b[l])oracle[l].process(x);};
 for(unsigned i=0;i<128;++i)push();
 J::Window w;ck(j->window(256,w)&&w.first==0&&w.last==128);
 BlockReplayGroup<48> g;std::atomic<bool> ok{false};std::thread worker([&]{ok=buildBlockGroup(*j,w,coeff,1,g);});for(unsigned i=0;i<4;++i)push();worker.join();ck(ok);
 std::size_t work=0;ck(catchUpBlockGroup(*j,g,1,0,work)==CatchUp::pending&&work==0);
 ck(catchUpBlockGroup(*j,g,1,1,work)==CatchUp::pending&&work==1&&g.next[0]==129&&g.next[1]==128);
 unsigned calls=0;for(;;){auto r=catchUpBlockGroup(*j,g,1,96,work);ck(work<=96);++calls;if(r==CatchUp::ready)break;ck(r==CatchUp::pending&&calls<8);push();}ck(calls==3);
 for(auto n:g.next)ck(n==j->clock());
 auto b=signal(j->clock());for(unsigned l=0;l<48;++l)for(double x:b[l])ck(g.sections[l].process(x)==oracle[l].process(x));
 ck(catchUpBlockGroup(*j,g,2,96,work)==CatchUp::stale&&work==0);ck(buildBlockGroup(*j,w,coeff,2,g));j->reset();ck(catchUpBlockGroup(*j,g,2,96,work)==CatchUp::stale);ck(!buildBlockGroup(*j,w,coeff,2,g));
 // Deliberately hold a cell across wrap. The audio writer never waits;
 // it publishes a clock hole, which the worker and catch-up reject.
 using Small=BlockReplayJournal<1,4,2>;Small small;Small::Block s{{{1.,2.,3.,4.}}};ck(small.push(s));ck(small.push(s));std::atomic<bool> held{false},release{false},readOK{false};
 std::thread reader([&]{readOK=small.visit(0,[&](const Small::Block& v)noexcept{held=true;while(!release.load())std::this_thread::yield();if(v[0][0]!=1.)std::abort();});});while(!held.load())std::this_thread::yield();ck(!small.push(s)&&small.clock()==3);release=true;reader.join();ck(readOK);Small::Block out;ck(!small.copy(2,out)&&!small.copy(0,out));
 Small::Window sw;ck(small.window(2,sw));std::array<Coeff,1> sc{coeff[0]};BlockReplayGroup<1> sg;ck(!buildBlockGroup(small,sw,sc,1,sg));ck(small.push(s));ck(small.copy(3,out)&&out==s);small.reset();ck(!small.copy(3,out));s[0][0]=NAN;ck(small.push(s)&&small.copy(4,out)&&out[0][0]==0.);
 // Concurrent wrap stress with exact accepted-block checks.
 auto stress=std::make_unique<J>();std::atomic<bool> done{false},valid{true};std::atomic<unsigned> accepted{0},rejected{0};
 std::thread scan([&]{while(!done.load()){J::Window v;if(!stress->window(8,v)||v.first==v.last)continue;J::Block got;if(!stress->copy(v.first,got)){++rejected;continue;}if(got!=signal(v.first)){valid=false;break;}++accepted;}});
 unsigned dropped=0;for(unsigned i=0;i<2000;++i){if(!stress->push(signal(i)))++dropped;if(i%16==0)std::this_thread::yield();}done=true;scan.join();ck(valid&&stress->clock()==2000);J::Window final;ck(stress->window(1,final));
 // Diagnostic publication cost: prepared input, 48 lanes x 64 samples.
 auto scalar=std::make_unique<std::array<ReplayJournal<16384>,48>>();auto batch=std::make_unique<J>();auto input=signal(0);constexpr unsigned reps=512;std::array<double,7> st{},bt{};
 for(unsigned k=0;k<7;++k){auto start=std::chrono::steady_clock::now();for(unsigned i=0;i<reps;++i)for(unsigned l=0;l<48;++l)for(double x:input[l])(*scalar)[l].push(x);st[k]=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/reps;
 start=std::chrono::steady_clock::now();for(unsigned i=0;i<reps;++i)batch->push(input);bt[k]=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/reps;}
 std::sort(st.begin(),st.end());std::sort(bt.begin(),bt.end());ck(batch->clock()==7*reps);
 std::cout<<checks<<" checks passed; catch-up calls "<<calls<<"; concurrent reads "<<accepted<<" rejected "<<rejected<<" dropped "<<dropped<<"\nmedian us per 48x64 block scalar "<<st[3]<<" batch "<<bt[3]<<"; bytes "<<sizeof(*scalar)<<" / "<<sizeof(J)<<'\n';
}
