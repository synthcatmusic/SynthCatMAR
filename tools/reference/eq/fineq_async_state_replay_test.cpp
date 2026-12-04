#include "AsyncStateReplay.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>
using namespace synthcat::eq;
using namespace synthcat::eq::research;
unsigned long long checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
double signal(std::uint64_t n){return .13*std::sin(double(n)*.007)+.09*std::cos(double(n)*.19);}
int main(){
    Coeff c;ck(design(48000.,{Shape::bell,10.,12.,30.,1.},c));
    auto j=std::make_unique<ReplayJournal<16384>>();Section oracle;ck(oracle.set(c));
    for(unsigned i=0;i<8192;++i){ck(j->push(signal(i)));oracle.process(signal(i));}
    ReplayJournal<16384>::Window w;ck(j->window(16384,w)&&w.first==0&&w.last==8192);
    SeedMailbox box;std::atomic<bool> built{false},go{false};
    std::thread worker([&]{while(!go.load())std::this_thread::yield();ReplaySeed seed;built=buildSeed(*j,w,c,1,seed)&&box.push(seed);});
    go=true;for(unsigned i=8192;i<9216;++i){ck(j->push(signal(i)));oracle.process(signal(i));}worker.join();ck(built);
    ReplaySeed seed;ck(box.pop(seed)&&!box.pop(seed));std::size_t work=0,total=0;
    for(unsigned i=0;i<16;++i){const auto r=catchUp(*j,seed,1,64,work);ck(work==64);total+=work;ck(r==(i==15?CatchUp::ready:CatchUp::pending));}
    ck(total==1024&&seed.next==j->clock());
    for(unsigned i=9216;i<13312;++i){const double x=signal(i);ck(seed.section.process(x)==oracle.process(x));ck(j->push(x));}
    // A real advancing block clock: a bounded budget greater than block size
    // catches the writer while the old filter would continue rendering audio.
    ck(j->window(16384,w));ck(buildSeed(*j,w,c,7,seed));
    for(unsigned i=0;i<2048;++i){const auto x=signal(j->clock());ck(j->push(x));oracle.process(x);}
    unsigned blocks=0;for(;;){const auto result=catchUp(*j,seed,7,512,work);ck(work<=512);++blocks;
        if(result==CatchUp::ready)break;
        ck(result==CatchUp::pending&&blocks<16);
        for(unsigned i=0;i<257;++i){const auto x=signal(j->clock());ck(j->push(x));oracle.process(x);}
    }
    ck(blocks==8&&seed.next==j->clock());
    for(unsigned i=0;i<4096;++i){const auto x=signal(j->clock());ck(seed.section.process(x)==oracle.process(x));ck(j->push(x));}
    // Truncated replay has an exact finite-window oracle, not infinite history.
    ck(j->window(2048,w));Section truncated;ck(truncated.set(c));for(auto i=w.first;i<w.last;++i)truncated.process(signal(i));
    ck(buildSeed(*j,w,c,2,seed));for(unsigned i=0;i<256;++i){double x=signal(w.last+i);ck(seed.section.process(x)==truncated.process(x));}
    ck(catchUp(*j,seed,3,64,work)==CatchUp::stale&&!seed.valid&&work==0);
    ck(buildSeed(*j,w,c,3,seed));j->reset();ck(catchUp(*j,seed,3,64,work)==CatchUp::stale);ck(!buildSeed(*j,w,c,3,seed));
    ck(j->window(16384,w)&&w.first==w.last);ck(j->push(NAN));double value=1.;ck(j->read(w.last,value)&&value==0.);
    ck(j->window(1,w));ck(buildSeed(*j,w,c,4,seed));ck(box.push(seed)&&!box.push(seed)&&box.pop(seed));
    for(unsigned i=0;i<16385;++i)ck(j->push(signal(j->clock())));
    ck(!buildSeed(*j,w,c,4,seed));ck(j->window(16384,w));ck(buildSeed(*j,w,c,5,seed));
    for(unsigned i=0;i<16385;++i)ck(j->push(signal(j->clock())));
    ck(catchUp(*j,seed,5,64,work)==CatchUp::stale&&work==0);
    // Concurrent overwrites: accepted windows must reproduce exactly the tagged input.
    auto stress=std::make_unique<ReplayJournal<1024>>();std::atomic<bool> done{false},ok{true};std::atomic<unsigned> good{0},bad{0};
    std::thread reader([&]{while(!done.load()){ReplayJournal<1024>::Window v;if(!stress->window(512,v))continue;ReplaySeed s;if(!buildSeed(*stress,v,c,1,s)){++bad;continue;}Section ref;if(!ref.set(c)){ok=false;break;}for(auto i=v.first;i<v.last;++i)ref.process(signal(i));if(s.section.process(.1)!=ref.process(.1)){ok=false;break;}++good;}});
    for(unsigned i=0;i<200000;++i){ck(stress->push(signal(i)));if(i%256==0)std::this_thread::yield();}done=true;reader.join();ck(ok);
    ReplayJournal<1024>::Window final;ck(stress->window(512,final)&&final.last==200000);
    std::cout<<checks<<" checks passed; concurrent accepted "<<good<<", overwritten "<<bad<<"\n";
}
