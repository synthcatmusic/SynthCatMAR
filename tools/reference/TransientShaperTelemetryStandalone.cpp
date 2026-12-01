#include "Source/DSP/Dynamics/TransientShaperTelemetry.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <thread>
using T=synthcat::dynamics::TransientShaperTelemetry;
int main(){
    T t;T::Snapshot s;assert(!t.read(s));
    for(int i=-24000;i<=24000;++i){
        const double x=i/1000.;t.publish(x,x);assert(t.read(s));
        assert(std::abs(s.minimumDb-x)<=.005002&&s.minimumDb==s.maximumDb);
    }
    t.publish(-100.,100.);assert(t.read(s)&&s.minimumDb==-24.f&&s.maximumDb==24.f);
    t.publish(2.,-2.);assert(!t.read(s));
    t.publish(std::numeric_limits<double>::quiet_NaN(),0.);assert(!t.read(s));
    t.publish(-2.,2.);assert(t.read(s));auto previous=s.sequence;t.invalidate();assert(!t.read(s)&&s.sequence==0);
    t.publish(-2.,2.);assert(t.read(s)&&s.sequence!=previous);
    t.invalidate();std::atomic<bool> done{false};
    std::thread writer([&]{for(int i=0;i<200000;++i){if(i%997==0)t.invalidate();double x=(i%2401)/100.;t.publish(-x,x);}done.store(true,std::memory_order_release);});
    unsigned reads=0;do{if(t.read(s)){assert(s.sequence!=0&&s.minimumDb==-s.maximumDb&&s.minimumDb>=-24.f&&s.maximumDb<=24.f);++reads;}}while(!done.load(std::memory_order_acquire));writer.join();
    assert(t.read(s));std::cout<<"48001 quantization cases and "<<reads<<" coherent concurrent snapshots passed\n";
}
