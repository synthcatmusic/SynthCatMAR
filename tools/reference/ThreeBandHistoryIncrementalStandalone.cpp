#include "Source/DSP/Dynamics/ThreeBandHistory.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <numeric>
#include <string>
#include <thread>
#include <vector>
using H=synthcat::dynamics::ThreeBandHistory;
static void check(bool b){if(!b){std::cerr<<"FAIL\n";std::exit(1);}}
static float value(std::uint64_t end){return float(end%997+1)/1024.f;}
static void push(H& h,float v,unsigned frames){const std::array<double,3> a{v,2.*v,3.*v},r{-v/2.,v,-2.*v},g{.5,2.,0.},gain{.25,.5,1.};for(unsigned i=0;i<frames;++i)h.push(a,r,g,g,gain);}
static bool verify(const H::Bin& b,std::uint64_t end){const auto v=value(end);const std::array<H::Band,3> expected{{{v,v*.5f,.25f},{v*2,v*4,.5f},{v*3,0.f,1.f}}};for(unsigned k=0;k<3;++k)if(b[k].inputPeak!=expected[k].inputPeak||b[k].outputPeak!=expected[k].outputPeak||b[k].minGain!=expected[k].minGain)return false;return true;}
static bool verify(const H::Snapshot& s){for(unsigned i=0;i<s.count;++i)if(!verify(s.bins[i],s.end-s.count+i+1))return false;return s.count>0&&s.count<=H::capacity;}
static void bench(bool reuse){H h;h.prepare(44100.);H::Snapshot s;std::uint64_t n=0;for(unsigned i=0;i<512;++i){++n;push(h,value(n),441);}check(h.read(s,reuse)&&verify(s));std::vector<double> timings;timings.reserve(6000);for(unsigned j=0;j<6000;++j){for(unsigned k=0;k<3;++k){++n;push(h,value(n),441);}const auto a=std::chrono::steady_clock::now();const bool ok=h.read(s,reuse);const auto b=std::chrono::steady_clock::now();check(ok&&s.end==n&&s.count==512&&verify(s));timings.push_back(std::chrono::duration<double,std::micro>(b-a).count());}std::sort(timings.begin(),timings.end());std::cout<<(reuse?"incremental":"full")<<','<<timings.size()<<','<<std::accumulate(timings.begin(),timings.end(),0.)/double(timings.size())<<','<<timings[timings.size()/2]<<','<<timings[timings.size()*95/100]<<'\n';}
int main(int argc,char** argv){if(argc==2&&std::string(argv[1])=="--benchmark"){std::cout<<"mode,n,mean_us,p50_us,p95_us\n";for(bool reuse:{false,true,true,false})bench(reuse);return 0;}
 H h;h.prepare(44100.);std::atomic<bool> done{false},valid{true};std::atomic<unsigned> reads{0};
 auto reader=[&]{H::Snapshot s;while(!done.load()){if(h.read(s,true)){if(!verify(s))valid.store(false);++reads;}else if(s.count)valid.store(false);}};
 std::thread a(reader),b(reader);unsigned frames=441;for(unsigned i=0;i<4000;++i){if(i%91==0){frames=frames==441?480:441;h.prepare(frames==441?44100.:48000.);}else if(i%57==0)h.reset();push(h,value(i+1),frames);}done.store(true);a.join();b.join();check(valid.load()&&reads.load()>0);std::cout<<"PASS: two readers, 4000 publications, "<<reads.load()<<" validated incremental snapshots\n";
}
