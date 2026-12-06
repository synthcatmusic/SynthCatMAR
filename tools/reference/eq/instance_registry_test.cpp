#include "Source/DSP/Analysis/InstanceSpectrumRegistry.h"
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <set>
using R=synthcat::dsp::InstanceSpectrumRegistry;
namespace {
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
R::Spectrum frame(float db){R::Spectrum s;s.sampleRate=48000.;s.db.fill(db);return s;}
}
int main(){
    R registry;
    ck(registry.read().count==0);
    std::array<R::Lease,R::capacity> leases;
    std::set<R::Id> identities;
    for(auto& lease:leases){lease=registry.join();ck(bool(lease));ck(identities.insert(lease.id()).second);}
    ck(!registry.join());ck(registry.read().count==R::capacity);
    auto& a=leases[0];auto old=a.id();auto epoch=a.beginStream();ck(epoch==1);
    ck(registry.read(old).count==R::capacity-1);
    ck(!a.publish(0,1,frame(-20),R::Clock::now()));
    ck(!a.publish(epoch,0,frame(-20),R::Clock::now()));
    ck(a.publish(epoch,1,frame(-20),R::Clock::now()));
    auto snap=registry.read();ck(snap.entries[0].fresh&&snap.entries[0].spectrum.db[0]==-20);
    ck(!a.publish(epoch,1,frame(-10),R::Clock::now()));
    ck(!a.publish(epoch,2,frame(-10),R::Clock::now()-std::chrono::seconds(1)));
    ck(!a.publish(epoch,2,frame(-10),R::Clock::now()+std::chrono::seconds(1)));
    auto invalid=frame(-20);invalid.db[9]=std::numeric_limits<float>::quiet_NaN();
    ck(!a.publish(epoch,2,invalid,R::Clock::now()));
    invalid=frame(-20);invalid.sampleRate=0.;ck(!a.publish(epoch,2,invalid,R::Clock::now()));
    const auto newEpoch=a.beginStream();ck(newEpoch==2&&!registry.read().entries[0].fresh);
    ck(!a.publish(epoch,3,frame(-10),R::Clock::now()));
    ck(a.publish(newEpoch,1,frame(-10),R::Clock::now()-std::chrono::seconds(2)));
    snap=registry.read();ck(!snap.entries[0].fresh&&snap.entries[0].sequence==0&&snap.entries[0].spectrum.sampleRate==0.);
    ck(a.publish(newEpoch,2,frame(-10),R::Clock::now()));
    R::Lease moved(std::move(a));ck(!a&&moved.id()==old);moved.reset();
    a=registry.join();ck(a.id()!=old&&identities.insert(a.id()).second);
    ck(registry.read(old).count==R::capacity);
    for(auto& lease:leases){lease.reset();}
    ck(registry.read().count==0);
    ck(R::frequency(0)==20.&&R::frequency(R::points-1)==20000.);
    for(unsigned i=1;i<R::points;++i)ck(R::frequency(i)>R::frequency(i-1));
    // Concurrent registration, publication and multi-reader enumeration.
    constexpr int producers=8, frames=6000;
    std::atomic<int> done{0},errors{0};std::array<std::thread,producers> threads;
    for(int p=0;p<producers;++p)threads[p]=std::thread([&,p]{
        auto l=registry.join();if(!l){++errors;++done;return;}
        auto e=l.beginStream();for(int i=1;i<=frames;++i){
            if(!l.publish(e,R::Id(i),frame(float(-100+p*10+i%10)),R::Clock::now()))++errors;
        }++done;
    });
    auto reader=[&]{for(int n=0;n<10000;++n){auto s=registry.read();
        for(unsigned i=0;i<s.count;++i){const auto& a=s.entries[i];
            if(a.id==0)++errors;
            for(unsigned j=i+1;j<s.count;++j)if(a.id==s.entries[j].id)++errors;
            if(a.fresh){if(a.epoch!=1||a.sequence==0||a.spectrum.sampleRate!=48000.)++errors;
                for(float v:a.spectrum.db)if(v!=a.spectrum.db[0])++errors;
            }else if(a.sequence!=0||a.spectrum.sampleRate!=0.)++errors;
        }
    }};
    std::thread second(reader);reader();second.join();for(auto& t:threads)t.join();
    ck(done==producers&&errors==0&&registry.read().count==0);
    std::cout<<checks<<" deterministic checks; "<<producers*frames<<" concurrent publications; 20000 snapshot reads passed\n";
}
