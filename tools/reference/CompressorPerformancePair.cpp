#include "Source/DSP/Dynamics/CompressorBlockCore.h"
#include "baseline/CompressorBlockCore.h"
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <vector>
#include <type_traits>
#include <string>
namespace {
using A=baseline::dynamics::CompressorBlockCore;
using B=synthcat::dynamics::CompressorBlockCore;
using Clock=std::chrono::steady_clock;
unsigned long long checks=0;
void check(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
bool exact(float a,float b){return std::memcmp(&a,&b,sizeof a)==0;}
template<class Core> void targets(Core& c,int i){
    const double v=static_cast<double>(i%7);
    using Mix=std::conditional_t<std::is_same_v<Core,A>,baseline::dynamics::CompressorMixSettings,synthcat::dynamics::CompressorMixSettings>;
    c.setTargets({-20.-v,1.+v,2.+v,.01+v,1.+100*v},{-12.+4*v,v/6.,v/6.,static_cast<decltype(Mix{}.mode)>(i%2)});
}
void equivalence(){
    for(double fs:{8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.})for(int nc:{1,2}){
        A a;B b;check(a.prepare(fs,nc));check(b.prepare(fs,nc));
        std::mt19937 rng(777);std::uniform_real_distribution<float>d(-2,2);
        std::array<float,2048> al{},ar{},bl{},br{};
        for(int i=0;i<600;++i){
            if(i%3==0){targets(a,i/3);targets(b,i/3);}
            if(i==300){a.reset();b.reset();}
            const int n=1+static_cast<int>(rng()%2048);
            for(int j=0;j<n;++j){al[j]=bl[j]=d(rng);ar[j]=br[j]=d(rng);}
            if(i%19==0){al[0]=bl[0]=std::numeric_limits<float>::quiet_NaN();ar[0]=br[0]=-0.f;}
            float* ap[]{al.data(),ar.data()},*bp[]{bl.data(),br.data()};check(a.process(ap,nc,n)&&b.process(bp,nc,n));
            for(int j=0;j<n;++j){check(exact(al[j],bl[j]));if(nc==2)check(exact(ar[j],br[j]));}
            const auto ag=a.lastMinimumGain();const auto bg=b.lastMinimumGain();check(ag.left==bg.left&&ag.right==bg.right);
            if(i%11==0){baseline::dynamics::CompressorHistory::Snapshot ah;synthcat::dynamics::CompressorHistory::Snapshot bh;
                check(a.readHistory(ah)&&b.readHistory(bh));check(ah.count==bh.count&&ah.end==bh.end&&ah.secondsPerBin==bh.secondsPerBin);
                for(unsigned j=0;j<ah.count;++j)check(ah.bins[j].input==bh.bins[j].input&&ah.bins[j].output==bh.bins[j].output&&ah.bins[j].gain==bh.bins[j].gain);
            }
        }
    }
}
struct Result{double ms,checksum;};
template<class Core> Result run(double fs,int block,int scenario,int blocks){
    Core c;using Mix=std::conditional_t<std::is_same_v<Core,A>,baseline::dynamics::CompressorMixSettings,synthcat::dynamics::CompressorMixSettings>;
    using Mode=decltype(Mix{}.mode);
    c.prepare(fs,2,{-24,4,6,10,100},30,{3,1,scenario==1?.4:1.,static_cast<Mode>(scenario==1?1:0)});
    std::array<float,2048> l{},r{},sl{},sr{};
    std::mt19937 rng(42);std::uniform_real_distribution<float>d(-.9f,.9f);
    for(int i=0;i<block;++i){sl[i]=d(rng);sr[i]=d(rng);}
    float* ptr[]{l.data(),r.data()};double checksum=0.;
    auto tick=[&](int i){if(scenario==2&&i%7==0)targets(c,i/7);l=sl;r=sr;c.process(ptr,2,block);checksum+=l[0]+r[0];};
    for(int i=0;i<200;++i)tick(i);
    const auto start=Clock::now();for(int i=0;i<blocks;++i)tick(i);
    return {std::chrono::duration<double,std::milli>(Clock::now()-start).count(),checksum};
}
}
int main(int argc,char** argv){
    equivalence();std::cerr<<checks<<" exact checks passed\n";
    if(argc>1&&std::string(argv[1])=="--verify-only")return 0;
    std::cout<<"rate,block,scenario,order,baseline_ms,candidate_ms,ratio\n"<<std::fixed<<std::setprecision(6);
    for(double fs:{48000.,96000.,192000.})for(int block:{128,256})for(int scenario:{0,1,2}){
        const int blocks=static_cast<int>(524288/block);
        for(int order=0;order<4;++order){
            Result a{},b{};if(order==0||order==3){a=run<A>(fs,block,scenario,blocks);b=run<B>(fs,block,scenario,blocks);}else{b=run<B>(fs,block,scenario,blocks);a=run<A>(fs,block,scenario,blocks);}
            check(a.checksum==b.checksum);std::cout<<fs<<','<<block<<','<<scenario<<','<<order<<','<<a.ms<<','<<b.ms<<','<<b.ms/a.ms<<'\n'<<std::flush;
        }
    }
}
