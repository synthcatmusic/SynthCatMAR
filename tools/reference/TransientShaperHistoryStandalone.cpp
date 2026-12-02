#include "Source/DSP/Dynamics/TransientShaperBlockCore.h"
#include <cassert>
#include <iostream>
#include <thread>
using namespace synthcat::dynamics;
using H=TransientShaperHistory;
int main(){
    H h;H::Snapshot full,inc;
    for(double fs:{8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.}){
        h.prepare(fs);assert(h.read(full)&&full.count==0);const auto n=static_cast<unsigned>(std::round(fs*.01));
        for(unsigned i=1;i<=600;++i){
            const float x=static_cast<float>(i);
            for(unsigned j=0;j<n;++j)h.push(-x,x,x*.25f,x*.5f,j==0?-12.:6.);
            assert(h.read(full)&&h.read(inc,true)&&full.count==inc.count&&full.end==inc.end&&full.secondsPerBin==inc.secondsPerBin);
            for(unsigned k=0;k<full.count;++k){const float v=static_cast<float>(i-full.count+k+1);assert((full.bins[k]==H::Bin{-v,v,v*.25f,v*.5f,-12.f,6.f}));assert(inc.bins[k]==full.bins[k]);}
        }
        h.reset();assert(h.read(inc,true)&&inc.count==0);h.push(1,1,1,1,0);assert(h.read(inc,true)&&inc.count==0);
    }
    h.prepare(8000.);inc.count=0;std::atomic<bool> done{false};
    std::thread writer([&]{for(unsigned i=1;i<=6000;++i){if(i%997==0)h.reset();const float x=static_cast<float>(i);for(int j=0;j<80;++j)h.push(-x,x,-x*.5f,x*.5f,6.);}done.store(true);});
    unsigned reads=0;do{if(h.read(inc,true)){++reads;for(unsigned k=0;k<inc.count;++k){const auto& b=inc.bins[k];assert(b[0]==-b[1]&&b[2]==b[0]*.5f&&b[3]==b[1]*.5f&&b[4]==6.f&&b[5]==6.f);if(k)assert(b[1]==inc.bins[k-1][1]+1);}}}while(!done.load());writer.join();assert(h.read(inc,true)&&inc.count&&inc.bins[inc.count-1][1]==6000.f);
    TransientShaperBlockCore core;assert(core.prepare(48000.,2,{12.,-6.},0.));float l[480],r[480];std::fill_n(l,480,.5f);std::fill_n(r,480,-.25f);float* p[]{l,r};assert(core.process(p,2,480));assert(core.readHistory(full)&&full.count==1);const auto b=full.bins[0];assert(b[0]==-.25f&&b[1]==.5f&&b[2]==-.25f&&b[3]==.5f&&b[5]>0.f);core.reset();assert(core.readHistory(full)&&full.count==0);
    std::cout<<"4800 bin publications across eight rates, wrap/reset, exact incremental read and "<<reads<<" coherent concurrent snapshots; dry mix / wet gain passed\n";
}
