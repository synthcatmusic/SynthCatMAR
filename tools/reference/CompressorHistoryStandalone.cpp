#include "Source/DSP/Dynamics/CompressorHistory.h"
#include <cassert>
#include <iostream>
#include <thread>
using synthcat::dynamics::CompressorHistory;
int main(){
 CompressorHistory h; CompressorHistory::Snapshot s;
 h.prepare(8000);assert(h.read(s)&&s.count==0);
 for(unsigned i=0;i<600;++i){for(unsigned j=0;j<80;++j){float v=static_cast<float>(i+1);h.push(v,-v*2,v*.5f,v*.25f,{.5,.25});}}
 assert(h.read(s)&&s.count==512&&s.end==600&&s.secondsPerBin==.01);
 for(unsigned i=0;i<s.count;++i){float v=static_cast<float>(89+i);auto b=s.bins[i];assert(b.input[0]==v&&b.input[1]==2*v&&b.output[0]==v*.5f&&b.output[1]==v*.25f&&b.gain[0]==.5f&&b.gain[1]==.25f);}
 h.reset();assert(h.read(s)&&s.count==0);for(int i=0;i<79;++i)h.push(1,2,3,4,{.25,.5});assert(h.read(s)&&s.count==0);h.push(2,3,4,5,{.5,.25});assert(h.read(s)&&s.count==1&&s.bins[0].input[0]==2&&s.bins[0].gain[0]==.25);
 h.reset();std::atomic<bool> done{false};std::thread writer([&]{for(unsigned i=1;i<=20000;++i)for(int j=0;j<80;++j)h.push(static_cast<float>(i),static_cast<float>(i)*2,static_cast<float>(i)*.5f,static_cast<float>(i)*.25f,{.5,.25});done.store(true);});unsigned successful=0;do {if(h.read(s)){++successful;for(unsigned i=0;i<s.count;++i){auto b=s.bins[i];assert(b.input[1]==2*b.input[0]&&b.output[0]==b.input[0]*.5f&&b.output[1]==b.input[0]*.25f&&b.gain[0]==.5f&&b.gain[1]==.25f);if(i)assert(b.input[0]==s.bins[i-1].input[0]+1);}}}while(!done.load());writer.join();assert(h.read(s)&&s.count==512&&s.bins[511].input[0]==20000);std::cout<<"history wrap/reset/concurrent coherence OK; "<<successful<<" coherent snapshots\n";
}
