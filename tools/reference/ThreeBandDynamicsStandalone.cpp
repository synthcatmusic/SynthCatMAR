#include "Source/DSP/Dynamics/ThreeBandDynamicsCore.h"
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <new>
#include <random>
#include <string>
using namespace synthcat::dynamics;
#ifdef SYNTHCAT_TRACK_NEW
namespace {thread_local bool tracking=false;thread_local unsigned allocations=0;}
void* operator new(std::size_t n){if(tracking)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete(void* p,std::size_t) noexcept {std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,std::size_t) noexcept {std::free(p);}
#endif
namespace {
unsigned long long checks=0;
void check(bool yes){++checks;if(!yes){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
using Settings=std::array<ThreeBandSettings,3>;
const Settings active{{{{-24.,4.,0.,2.,60.},DetectorMode::Peak,1.},{{-30.,3.,6.,5.,90.},DetectorMode::RMS,.35},{{-20.,6.,12.,.1,150.},DetectorMode::Peak,0.}}};
bool same(const ThreeBandFrame::Band& a,const ThreeBandFrame::Band& b){return a.inputLeft==b.inputLeft&&a.inputRight==b.inputRight&&a.outputLeft==b.outputLeft&&a.outputRight==b.outputRight&&a.gain.left==b.gain.left&&a.gain.right==b.gain.right;}
float finite(float x){return std::isfinite(x)?x:0.f;}
void verify(double fs,std::size_t part){
    ThreeBandDynamicsCore a,b,neutral,changed,mono;auto different=active;different[1].dynamics.ratio=1.;
    check(a.prepare(fs,180.,2500.,part,active)&&b.prepare(fs,180.,2500.,part,active)&&neutral.prepare(fs,180.,2500.,part)&&changed.prepare(fs,180.,2500.,part,different)&&mono.prepare(fs,180.,2500.,part,active));
    const auto d=a.latencySamples();check(d==static_cast<std::size_t>(std::llround(fs*.02))+part);check(!a.prepare(fs,180.,2500.,64,active)&&a.latencySamples()==d);
    const auto n=2*d+2049;std::vector<float> l(n),r(n);std::vector<ThreeBandFrame> blocks(n);
    std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.9f,.9f);for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng)*.25f;}
    l[1]=std::numeric_limits<float>::quiet_NaN();r[2]=std::numeric_limits<float>::infinity();l[3]=std::numeric_limits<float>::max();r[3]=-l[3];l[4]=std::numeric_limits<float>::denorm_min();
#ifdef SYNTHCAT_TRACK_NEW
    allocations=0;tracking=true;
#endif
    check(b.processBlock(nullptr,nullptr,nullptr,0));check(!b.processBlock(nullptr,r.data(),blocks.data(),1));check(!b.processBlock(l.data(),r.data(),blocks.data(),2049));
    for(std::size_t i=0;i<n;){const auto k=std::min(n-i,static_cast<std::size_t>(1+rng()%2048));check(b.processBlock(l.data()+i,r.data()+i,blocks.data()+i,k));i+=k;}
    bool midChanged=false;
    for(std::size_t i=0;i<n;++i){
        const auto x=a.process(l[i],r[i]),y=neutral.process(l[i],r[i]),z=changed.process(l[i],r[i]),m=mono.process(l[i],l[i]);
        double sl=0.,sr=0.,scale=1.;
        for(std::size_t k=0;k<3;++k){
            const auto& q=x.bands[k];const auto& v=y.bands[k];const auto& w=m.bands[k];
            check(same(q,blocks[i].bands[k]));check(std::isfinite(q.outputLeft)&&std::isfinite(q.outputRight));
            check(q.gain.left>=0.&&q.gain.left<=1.&&q.gain.right>=0.&&q.gain.right<=1.);
            check(q.outputLeft==q.inputLeft*q.gain.left&&q.outputRight==q.inputRight*q.gain.right);
            check(q.inputLeft==v.inputLeft&&q.inputRight==v.inputRight);
            check(v.gain.left==1.&&v.gain.right==1.&&v.inputLeft==v.outputLeft&&v.inputRight==v.outputRight);
            check(w.inputLeft==w.inputRight&&w.outputLeft==w.outputRight&&w.gain.left==w.gain.right);
            if(k!=1)check(same(q,z.bands[k]));else {check(z.bands[k].gain.left==1.&&z.bands[k].gain.right==1.);midChanged=midChanged||q.gain.left<.99;}
            sl+=v.outputLeft;sr+=v.outputRight;scale=std::max({scale,std::abs(v.outputLeft),std::abs(v.outputRight)});
        }
        check(x.bands[0].gain.left==x.bands[0].gain.right);
        const double dl=i<d?0.:finite(l[i-d]),dr=i<d?0.:finite(r[i-d]);
        check(std::abs(sl-dl)<=scale*2.e-15&&std::abs(sr-dr)<=scale*2.e-15);
    }
    check(midChanged);a.reset();b.reset();
    for(std::size_t i=0;i<d+257;++i){const auto x=a.process(0,0),y=b.process(0,0);for(std::size_t k=0;k<3;++k)check(same(x.bands[k],y.bands[k])&&x.bands[k].outputLeft==0.&&x.bands[k].outputRight==0.&&x.bands[k].gain.left==1.&&x.bands[k].gain.right==1.);}
#ifdef SYNTHCAT_TRACK_NEW
    tracking=false;check(allocations==0);
#endif
}
void oracle(double fs){
    ThreeBandDynamicsCore c;check(c.prepare(fs,180.,2500.,256,active));
    std::cout<<std::setprecision(17)<<"left,right";for(int k=0;k<3;++k)for(const auto* name:{"in_l","in_r","out_l","out_r","gain_l","gain_r"})std::cout<<','<<k<<'_'<<name;std::cout<<'\n';
    const auto n=static_cast<int>(c.latencySamples()+fs*.16);unsigned rng=421;
    for(int i=0;i<n;++i){
        const double t=double(i)/fs,phase=std::fmod(t,.04),env=phase<.02?1.:.12;
        rng=1664525u*rng+1013904223u;const double noise=double(rng)/4294967296.-.5;
        const float l=static_cast<float>(env*(.3*std::sin(6.283185307179586*90*t)+.25*std::sin(6.283185307179586*850*t)+.25*noise));
        const float r=static_cast<float>(env*(.15*std::sin(6.283185307179586*120*t)+.1*std::sin(6.283185307179586*1100*t)-.1*noise));
        const auto y=c.process(l,r);std::cout<<l<<','<<r;for(const auto& b:y.bands)std::cout<<','<<b.inputLeft<<','<<b.inputRight<<','<<b.outputLeft<<','<<b.outputRight<<','<<b.gain.left<<','<<b.gain.right;std::cout<<'\n';
    }
}
}
int main(int argc,char** argv){
    if(argc==3&&std::string(argv[1])=="--oracle"){oracle(std::stod(argv[2]));return 0;}
#ifdef SYNTHCAT_TRACK_NEW
    void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
#endif
    ThreeBandDynamicsCore empty;check(!empty.processBlock(nullptr,nullptr,nullptr,0));check(empty.process(1,1).bands[0].outputLeft==0.);
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})verify(fs,p);
    std::cout<<checks<<" checks passed\n";
}
