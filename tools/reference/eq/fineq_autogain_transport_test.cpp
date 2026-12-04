#include "DSP/EQ/EQAutoGainTransport.h"
#include <cstdlib>
#include <iostream>
using T=synthcat::eq::EQAutoGainTransport;
int main(){unsigned checks=0;auto check=[&](bool ok){++checks;if(!ok){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 for(auto count:{1u,257u,2048u,8192u}){
    T t;check(!t.valid());t.observe(3,count,true,0);check(t.valid());check(t.token()==3);
    t.observe(3,count,true,count);check(t.valid());t.observe(3,count,true,2*count+1);check(!t.valid());
    t.observe(3,count,true,0);check(!t.valid());t.observe(5,count,true,-10000);check(t.valid());
    t.observe(5,count,true,-10000+static_cast<std::int64_t>(count));check(t.valid());
    t.observe(5,count,false);check(!t.valid());t.observe(7,count,false,0);check(!t.valid());
    t.observe(9,count,true);check(t.valid());t.observe(9,count,true,500);check(t.valid());
    t.observe(9,0,false,12);check(t.valid());t.observe(9,count,true,500+count);check(t.valid());
    t.observe(9,count,true);check(t.valid());t.observe(9,count,true,100);check(t.valid());
    t.observe(11,count,true,std::numeric_limits<std::int64_t>::max());check(!t.valid());
    t.observe(12,count,true);check(!t.valid());t.observe(13,count,true,0);check(t.valid());
 }
 std::cout<<checks<<" checks PASS\n";
}
