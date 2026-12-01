#include "Source/DSP/Dynamics/ThreeBandMixCore.h"
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <new>
#include <random>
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
unsigned long long checks=0;double worst=0.;
void check(bool yes){++checks;if(!yes){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
bool bits(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
float finite(float x){return std::isfinite(x)?x:0.f;}
float clip(double x){constexpr double f=std::numeric_limits<float>::max();return static_cast<float>(std::clamp(x,-f,f));}
const std::array<ThreeBandSettings,3> active{{{{-24.,4.,0.,2.,60.},DetectorMode::Peak,1.},{{-30.,3.,6.,5.,90.},DetectorMode::RMS,.35},{{-20.,6.,12.,.1,150.},DetectorMode::Peak,0.}}};
// Closed-form ramp oracle: starting value and age, not incremental step recurrence.
struct R {double start=1.,target=1.;unsigned age=0,length=1;
    double value() const {return age>=length?target:start+(target-start)*static_cast<double>(age)/length;}
    void set(double x,unsigned n){if(x!=target){start=value();target=x;age=0;length=n;}}
    double tick(){if(age<length)++age;return value();}
    void snap(){age=length;}
};
struct Oracle {
    std::array<R,3> makeup,mix,mask;R wet,on;unsigned length;
    explicit Oracle(unsigned n):length(n){}
    void set(const ThreeBandMixSettings& s){bool solo=false;for(auto b:s.bands)solo|=b.solo;for(unsigned k=0;k<3;++k){auto b=s.bands[k];makeup[k].set(std::pow(10.,b.makeupDb/20.),length);mix[k].set(b.mix,length);mask[k].set(!b.mute&&(!solo||b.solo),length);}wet.set(s.mix,length);on.set(!s.bypass,length);}
    void snap(){for(auto* arr:{&makeup,&mix,&mask})for(auto& x:*arr)x.snap();wet.snap();on.snap();}
    std::array<float,2> process(const ThreeBandFrame& x,float l,float r){double a=0.,b=0.;bool neutralL=true,neutralR=true;for(unsigned k=0;k<3;++k){const auto& y=x.bands[k];const double g=makeup[k].tick(),m=mix[k].tick(),v=mask[k].tick();a+=v*((1-m)*y.inputLeft+m*g*y.outputLeft);b+=v*((1-m)*y.inputRight+m*g*y.outputRight);neutralL&=v*((1-m)+m*g*y.gain.left)==1.;neutralR&=v*((1-m)+m*g*y.gain.right)==1.;}const double w=wet.tick()*on.tick();return {w==0.||neutralL?l:clip((1-w)*l+w*a),w==0.||neutralR?r:clip((1-w)*r+w*b)};}
};
void verify(double fs,std::size_t p,int nc){
    ThreeBandMixCore a,b,neutral;ThreeBandDynamicsCore ref;ThreeBandMixSettings initial;initial.bypass=true;
    check(a.prepare(fs,nc,180.,2500.,p,active,initial)&&b.prepare(fs,nc,180.,2500.,p,active,initial)&&ref.prepare(fs,180.,2500.,p,active)&&neutral.prepare(fs,nc,180.,2500.,p));
    const auto d=a.latencySamples();const auto ramp=static_cast<unsigned>(std::llround(fs*.02));check(d==ramp+p);
    check(!a.prepare(fs,3)&&a.latencySamples()==d);check(!a.prepare(fs,nc,180.,2500.,64)&&a.latencySamples()==d);
    Oracle oracle(ramp);oracle.set(initial);oracle.snap();
    const unsigned step=ramp/2+17;const auto n=d+step*17+2*ramp+31;
    std::vector<float> l(n),r(n),bl(n),br(n);std::mt19937 rng(31);std::uniform_real_distribution<float> u(-.8f,.8f);
    for(std::size_t i=0;i<n;++i){l[i]=u(rng);r[i]=u(rng)*.3f;}l[3]=-0.f;r[4]=std::numeric_limits<float>::quiet_NaN();l[5]=std::numeric_limits<float>::infinity();
    bl=l;br=r;
    std::array<ThreeBandMixSettings,18> schedule{};schedule[0]=initial;
    schedule[1].bands[0].makeupDb=6.;schedule[1].bands[1].mix=.2;
    schedule[2]=schedule[1];schedule[2].bands[0].solo=true;schedule[2].bands[2].solo=true;
    schedule[3]=schedule[2];schedule[3].bands[0].mute=true;
    schedule[4]=schedule[3];schedule[4].mix=.35;
    schedule[5]=schedule[4];schedule[5].bypass=true;
    schedule[6]=schedule[5];schedule[6].bypass=false;schedule[6].bands[1].makeupDb=-24.;
    schedule[7]=schedule[6];schedule[7].bands[2].mute=true;
    schedule[8]=schedule[7];schedule[8].mix=1.;
    schedule[9]=schedule[8];schedule[10]=schedule[9];schedule[11]=schedule[10]; // all soloed bands muted
    schedule[12].mix=0.;schedule[13]=schedule[12];schedule[14]=schedule[13];schedule[15]=schedule[14];
    schedule[16].bands[1].makeupDb=24.;schedule[17]=schedule[16];
#ifdef SYNTHCAT_TRACK_NEW
    allocations=0;tracking=true;
#endif
    for(std::size_t i=0;i<n;){const auto index=std::min<std::size_t>(i/step,17);b.setTargets(schedule[index]);
        float sentinel=123.f;float* alias[]{&sentinel,&sentinel};
        check(b.processBlock(nullptr,nc,0)&&!b.processBlock(nullptr,nc,1)&&!b.processBlock(alias,nc,2049)&&!b.processBlock(alias,nc,-1)&&!b.processBlock(alias,3-nc,1));if(nc==2){float* missing[]{&sentinel,nullptr};check(!b.processBlock(alias,nc,1)&&!b.processBlock(missing,nc,1));}check(sentinel==123.f);
        const auto boundary=index==17?n:(index+1)*step;const int k=static_cast<int>(std::min({n-i,boundary-i,std::size_t(1+rng()%2048)}));float* ptr[]{bl.data()+i,br.data()+i};check(b.processBlock(ptr,nc,k));i+=k;}
    for(std::size_t i=0;i<n;++i){const auto index=std::min<std::size_t>(i/step,17);a.setTargets(schedule[index]);oracle.set(schedule[index]);
        const float inputR=nc==1?l[i]:r[i];const auto x=a.process(l[i],r[i]),v=neutral.process(l[i],r[i]);
        const float dl=i<d?0.f:finite(l[i-d]),dr=i<d?0.f:finite(nc==1?l[i-d]:r[i-d]);const auto y=oracle.process(ref.process(l[i],inputR),dl,dr);
        check(bits(x.left,bl[i])&&bits(nc==1?r[i]:x.right,br[i]));check(bits(v.left,dl)&&bits(v.right,dr));
        const double err=std::max(std::abs(double(x.left)-y[0]),std::abs(double(x.right)-y[1]));worst=std::max(worst,err);check(err<2e-6&&std::isfinite(x.left)&&std::isfinite(x.right));
        if(nc==1)check(bits(x.left,x.right));
        if(i>=10*step&&i<12*step)check(x.left==0.f&&x.right==0.f);
        if(i>=14*step&&i<16*step)check(bits(x.left,dl)&&bits(x.right,dr));
    }
    a.reset();b.reset();for(std::size_t i=0;i<d+257;++i){auto x=a.process(0,0),y=b.process(0,0);check(x.left==0.f&&x.right==0.f&&bits(x.left,y.left)&&bits(x.right,y.right));}
#ifdef SYNTHCAT_TRACK_NEW
    tracking=false;check(allocations==0);
#endif
    // Fixed endpoints over a complete delay and nonzero input, with active dynamics.
    for(int mode=0;mode<4;++mode){
        ThreeBandMixSettings s;
        if(mode<2){s.bands[0].solo=true;s.bands[0].mute=true;s.bands[2].makeupDb=24.;}
        if(mode==0)s.bypass=true;
        if(mode==1)s.mix=0.;
        if(mode==2)for(auto& band:s.bands){band.mix=0.;band.makeupDb=24.;}
        if(mode==3)for(auto& band:s.bands)band.mute=true;
        check(a.prepare(fs,nc,180.,2500.,p,active,s));
        for(std::size_t i=0;i<d+257;++i){const auto x=a.process(i==0?-0.f:1.25f,-.5f);
            const float dl=i<=d?(i==d?-0.f:0.f):1.25f,dr=nc==1?dl:i<d?0.f:-.5f;
            if(mode<3)check(bits(x.left,dl)&&bits(x.right,dr));else check(x.left==0.f&&x.right==0.f);
        }
    }
    // Extreme float input plus maximum positive makeup must never cast to infinity.
    ThreeBandMixSettings extreme;for(auto& band:extreme.bands)band.makeupDb=24.;check(a.prepare(fs,nc,180.,2500.,p,{},extreme));
    const auto f=std::numeric_limits<float>::max();for(std::size_t i=0;i<2*d+1;++i){const auto x=a.process(i==0?f:0.f,i==0?-f:0.f);check(std::isfinite(x.left)&&std::isfinite(x.right));if(i==d)check(x.left==f&&x.right==(nc==1?f:-f));}
    // Exact endpoints and sanitization; bypass stays warm (oracle above tracks active reference).
    ThreeBandMixSettings safe;safe.mix=std::numeric_limits<double>::quiet_NaN();safe.bands[0].makeupDb=std::numeric_limits<double>::infinity();safe.bands[1].mix=std::numeric_limits<double>::quiet_NaN();check(a.prepare(fs,nc,180.,2500.,p,{},safe));
    for(std::size_t i=0;i<d+2;++i){auto x=a.process(i==0?-0.f:.25f,.125f);if(i==d)check(bits(x.left,-0.f));if(i==d+1)check(x.left==.25f);}
}
}
int main(){
#ifdef SYNTHCAT_TRACK_NEW
    void* (*volatile f)(std::size_t)=::operator new;tracking=true;allocations=0;auto* p=f(8);tracking=false;::operator delete(p);check(allocations==1);
#endif
    ThreeBandMixCore empty;check(!empty.processBlock(nullptr,2,0)&&empty.process(1,1).left==0.f);
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.})for(std::size_t p:{128u,256u,512u})for(int nc:{1,2})verify(fs,p,nc);
    std::cout<<std::setprecision(12)<<checks<<" checks passed; max oracle float error "<<worst<<'\n';
}
