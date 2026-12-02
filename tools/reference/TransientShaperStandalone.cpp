#include "Source/DSP/Dynamics/TransientShaperCore.h"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <type_traits>
using namespace synthcat::dynamics;
static unsigned long long checks=0;
static void check(bool yes){++checks;if(!yes){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
static bool bits(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
static float fixture(unsigned i){return i<256?0.f:i<1024?.5f:i<2048?.0625f:i<3072?static_cast<float>(static_cast<int>(i%127)-63)/128.f:0.f;}
static void oracle(){
    std::cout<<std::setprecision(17)<<"rate,index,left,right,fast,slow_attack,slow_release,gain_db,out_left,out_right\n";
    for(double fs:{44100.,48000.,88200.,96000.,176400.,192000.}){
        TransientShaperCore c;c.prepare(fs,{6.,-4.});
        for(unsigned i=0;i<4096;++i){
            if(i==256)c.setTargets({-9.,8.});
            if(i==1024)c.setTargets({12.,-12.});
            if(i==2048)c.setTargets({0.,0.});
            if(i==3072)c.setTargets({4.,6.});
            const float l=fixture(i),r=-l*.5f;const auto y=c.process(l,r);
            std::cout<<fs<<','<<i<<','<<l<<','<<r<<','<<c.attackEnvelope()<<','<<c.slowAttackEnvelope()<<','<<c.slowReleaseEnvelope()<<','<<y.gainDb<<','<<y.left<<','<<y.right<<'\n';
        }
    }
}
int main(int argc,char** argv){
    if(argc==2&&std::strcmp(argv[1],"--oracle")==0){oracle();return 0;}
    static_assert(std::is_trivially_copyable_v<TransientShaperCore>);
    for(double fs:{8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.}){
        TransientShaperCore neutral,boost,cut,tailBoost,tailCut;
        neutral.prepare(fs);boost.prepare(fs,{12.,0.});cut.prepare(fs,{-12.,0.});tailBoost.prepare(fs,{0.,12.});tailCut.prepare(fs,{0.,-12.});
        const auto n=static_cast<unsigned>(std::round(fs*.1));
        double maxAttack=0.,minAttack=0.,maxTail=0.,minTail=0.;
        for(unsigned i=0;i<3*n;++i){
            const float l=i<n?.5f:i<2*n?.0625f:-0.f,r=-l*.5f;
            const auto a=neutral.process(l,r),b=boost.process(l,r),c=cut.process(l,r),d=tailBoost.process(l,r),e=tailCut.process(l,r);
            check(bits(a.left,l)&&bits(a.right,r)&&a.gainDb==0.);
            check(b.gainDb>=0.&&c.gainDb<=0.&&d.gainDb>=0.&&e.gainDb<=0.);
            check(std::abs(b.gainDb+c.gainDb)<1.e-12&&std::abs(d.gainDb+e.gainDb)<1.e-12);
            for(const auto& y:{b,c,d,e}){check(std::isfinite(y.left)&&std::isfinite(y.right)&&std::abs(y.gainDb)<=24.);check(bits(y.right,-y.left*.5f));}
            if(i<n){maxAttack=std::max(maxAttack,b.gainDb);minAttack=std::min(minAttack,c.gainDb);check(d.gainDb==0.&&e.gainDb==0.);}
            if(i>=n&&i<2*n){maxTail=std::max(maxTail,d.gainDb);minTail=std::min(minTail,e.gainDb);}
        }
        check(maxAttack>5.&&minAttack<-5.&&maxTail>5.&&minTail<-5.);
        neutral.prepare(fs);const auto a=neutral.process(std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity());check(a.left==0.f&&a.right==0.f);
        boost.prepare(fs,{100.,100.});cut.prepare(fs,{-100.,-100.});
        for(unsigned i=0;i<10000;++i){
            const float x=i%3==0?std::numeric_limits<float>::max():i%3==1?std::numeric_limits<float>::denorm_min():0.f;
            for(auto* c:{&boost,&cut}){auto y=c->process(x,-x);check(std::isfinite(y.left)&&std::isfinite(y.right)&&std::abs(y.gainDb)<=24.);}
        }
        neutral.prepare(fs,{6.,6.});neutral.setTargets({0.,0.});
        for(unsigned i=0;i<static_cast<unsigned>(fs);++i)neutral.process(0.f,0.f);
        const auto y=neutral.process(-0.f,0.f);check(bits(y.left,-0.f)&&y.gainDb==0.);
        boost.reset();boost.setTargets({std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()});boost.reset();check(boost.process(.5f,.5f).gainDb==0.);
    }
    std::cout<<checks<<" checks passed\n";
}
