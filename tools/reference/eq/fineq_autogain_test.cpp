#include "DSP/EQ/EQAutoGain.h"
#include <iostream>
#include <cstdlib>
#include <limits>
using A=synthcat::eq::EQAutoGain;
int main(){unsigned checks=0;auto check=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
for(double sr:{8000.,44100.,48000.,96000.,192000.,384000.})for(unsigned ch:{1u,2u})for(unsigned delay:{0u,4096u,20992u}){
 A a;check(a.prepare(sr,ch,delay));std::array<float,256> l{},r{};float* p[]={l.data(),r.data()};
 auto sample=[](long long i){return i<0?0.f:float(.2*std::sin(.03*i)+.1*std::cos(.011*i));};
 for(std::uint64_t start=0;start<std::uint64_t(3*sr)+delay+256;){const int n=int(std::min<std::uint64_t>(1+start%256,std::uint64_t(3*sr)+delay+256-start));for(int i=0;i<n;++i){l[i]=sample(start+i);r[i]=-l[i];}a.before(p,ch,n,1,true);for(int i=0;i<n;++i){l[i]=2*sample(static_cast<long long>(start+i)-delay);r[i]=-l[i];}a.after(p,ch,n,0);start+=n;}
 check(a.read().status==A::Status::complete);check(std::abs(a.read().db+6.020599913)<1e-6);check(a.read().seconds==3);check(!a.read().limited);check(a.gain()==1.);
 for(unsigned i=0;i<unsigned(std::ceil(.05*sr))+256;i+=256){l.fill(.25f);r.fill(-.25f);a.before(p,ch,256,1,true);a.after(p,ch,256,a.read().db);}check(std::abs(a.gain()-.5)<1e-8);check(std::abs(l.back()-.125f)<1e-7);if(ch==2)check(std::abs(r.back()+.125f)<1e-7);
 a.before(p,ch,256,3,false);a.after(p,ch,256,0);check(a.read().status==A::Status::invalid);
 a.reset(3);check(a.read().status==A::Status::idle);a.before(p,ch,256,3,true);a.after(p,ch,256,0);check(a.read().status==A::Status::idle);
 check(a.prepare(sr,ch,delay));check(a.gain()==1.);l.fill(0);r.fill(0);for(unsigned i=0;i<3*sr+delay+256;i+=256){a.before(p,ch,256,5,true);a.after(p,ch,256,0);}check(a.read().status==A::Status::invalid);
}
 A a;check(!a.prepare(0,2,0));check(!a.prepare(48000,3,0));check(!a.prepare(48000,2,20993));check(a.prepare(8000,1,0));std::array<float,256> x{};float* p[]={x.data()};for(int i=0;i<100;++i){x.fill(.1f);a.before(p,1,256,1,true);x.fill(.01f);a.after(p,1,256,0);}check(a.read().status==A::Status::complete);check(a.read().limited&&a.read().db==12.);a.before(p,1,256,3,true);x[0]=std::numeric_limits<float>::quiet_NaN();a.after(p,1,256,0);check(a.read().status==A::Status::invalid);std::cout<<checks<<" checks PASS\n";}
