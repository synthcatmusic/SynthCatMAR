#include "Source/Presets/EQFactoryPresets.h"
#include <iostream>
#include <set>
#include <string>
#include <memory>
#include <cmath>
#include <algorithm>
int main() {
 using namespace synthcat::eq;
 static const auto bank=factory::makeBank();
 std::set<std::string> names;
 unsigned cases=0, monoRejected=0, failures=0;
 uint64_t checkedSamples=0;
 double maxPeak=0;
 for(const auto& p:bank){
   if(!names.insert(std::string(p.category)+"/"+std::string(p.name)).second) ++failures;
   for(double fs:{44100.,48000.,96000.}) for(unsigned width:{1u,2u}){
     FixedEQConfiguration cfg;
     bool decoded=decodeUnifiedHostControls(p.controls.fixed,fs,width,cfg);
     if(width==1 && p.stereoOnly){ if(decoded)++failures; else ++monoRejected; continue; }
     unsigned delay=0;
     if(!decoded || !LiveFixedLatencyEQBridge::requiredLatency(cfg,delay)){std::cerr<<"decode "<<p.name<<" "<<fs<<" "<<width<<"\n";++failures;continue;}
     auto motor=std::make_unique<AutomaticEQHostController>();
     if(!motor->prepare(fs,width,p.controls)||motor->latencySamples()!=delay){std::cerr<<"prepare "<<p.name<<" "<<fs<<" "<<width<<"\n";++failures;continue;}
     ++cases;
     double peak=0;
     const int n=static_cast<int>(delay)+12288;
     for(int off=0;off<n;){
       const int count=std::min(n-off,127);
       float l[127],r[127];float* ptrs[]={l,r};
       for(int i=0;i<count;++i){
         const double t=(off+i)/fs;
         l[i]=float(.1*std::sin(2*3.141592653589793*83*t)+.06*std::sin(2*3.141592653589793*1100*t)+.04*std::sin(2*3.141592653589793*6200*t));
         r[i]=float(.08*std::sin(2*3.141592653589793*131*t)+.05*std::cos(2*3.141592653589793*2300*t));
       }
       if(!motor->processFloat(ptrs,width,count,[](int,unsigned) noexcept{return KeyPair{};})){++failures;break;}
       for(unsigned c=0;c<width;++c) for(int i=0;i<count;++i){
          const float v=ptrs[c][i];++checkedSamples;
          if(!std::isfinite(v))++failures;
          else peak=std::max(peak,std::abs(double(v)));
       }
       off+=count;
     }
     if(peak>2.0){std::cerr<<"excess output "<<p.name<<" peak "<<peak<<"\n";++failures;}
     maxPeak=std::max(maxPeak,peak);
   }
 }
 std::cout<<"presets="<<bank.size()<<" unique="<<names.size()<<" cases="<<cases<<" expected_mono_rejections="<<monoRejected<<" checked_samples="<<checkedSamples<<" max_peak="<<maxPeak<<" failures="<<failures<<"\n";
 return failures?1:0;
}
