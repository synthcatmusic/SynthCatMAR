#include "Source/DSP/Analysis/InstanceSpectrumPublisher.h"
#include "Source/GUI/Modules/InstanceManagerModel.h"
#include <cstdlib>
#include <iostream>
#include <thread>
using namespace synthcat::dsp;
using R=InstanceSpectrumRegistry;
using M=synthcat::gui::InstanceManagerModel;
using namespace std::chrono_literals;
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
int main(){
    R registry;InstanceSpectrumPublisher a(registry),b(registry),c(registry);
    M model;model.refresh(0,a.groupView(),R::Clock::now());ck(model.status()==M::Status::off);
    ck(!a.requestGroup(256)&&a.requestedGroup()==0);ck(!registry.join(0)&&!registry.join(256));
    ck(a.requestGroup(17)&&b.requestGroup(17)&&c.requestGroup(18));
    model.refresh(17,a.groupView(),R::Clock::now());ck(model.status()==M::Status::joining);
    a.service();model.refresh(17,a.groupView(),R::Clock::now());ck(model.status()==M::Status::empty);
    b.service();c.service();
    ck(a.groupView().peers.count==1&&a.groupView().peers.entries[0].id==b.identity());
    ck(b.groupView().peers.count==1&&c.groupView().peers.count==0);
    ck(!registry.readGroup(a.identity(),18).member&&!registry.readGroup(0,17).member);
    model.refresh(17,a.groupView(),R::Clock::now());ck(model.status()==M::Status::choosePeer&&model.selection()==0);
    ck(!model.select(c.identity(),R::Clock::now())&&!model.select(a.identity(),R::Clock::now()));
    ck(model.select(b.identity(),R::Clock::now())&&model.status()==M::Status::waiting);
    std::array<float,513> x{};x.fill(-20.f);
    auto feed=[&](InstanceSpectrumPublisher& p,std::uint64_t start){auto tag=p.tagForBlock(false);p.service();for(unsigned i=0;i<1024;++i)p.observe(tag,start+i);return p.frame(x.data(),x.data(),1024,48000,start+1024,R::Clock::now());};
    ck(feed(a,0)&&feed(b,0)&&feed(c,0));
    model.refresh(17,a.groupView(),R::Clock::now());ck(model.status()==M::Status::ready&&model.collision().peakScore==1.f);
    ck(model.localSpectrum().id==a.identity()&&model.remoteSpectrum().id==b.identity());
    auto snapshot=a.groupView();model.refresh(17,snapshot,R::Clock::now()+501ms);ck(model.status()==M::Status::waiting&&!model.remoteSpectrum().fresh&&model.collision().peakScore==0.f);
    model.refresh(17,a.groupView(),R::Clock::now());ck(model.status()==M::Status::ready);
    const auto old=a.identity(),oldTag=a.tagForBlock(false);
    ck(a.requestGroup(18));ck(!a.groupView().member);
    model.refresh(18,a.groupView(),R::Clock::now());ck(model.selection()==0&&model.status()==M::Status::joining);
    a.service();ck(a.identity()!=old&&a.groupView().peers.count==1&&a.groupView().peers.entries[0].id==c.identity());
    ck(b.groupView().peers.count==0&&!a.groupView().local.fresh);
    auto newTag=a.tagForBlock(false);a.service();ck(newTag!=oldTag);
    for(unsigned i=0;i<1024;++i)a.observe(oldTag,1024+i);
    ck(!a.frame(x.data(),x.data(),1024,48000,2048,R::Clock::now()));
    ck(feed(a,2048));model.refresh(18,a.groupView(),R::Clock::now());ck(model.status()==M::Status::choosePeer);
    ck(model.select(c.identity(),R::Clock::now())&&model.status()==M::Status::ready);
    // Rapid off/on or group round-trip must not reuse prior membership.
    const auto oldAgain=a.identity();a.requestGroup(17);a.requestGroup(18);ck(!a.groupView().member);a.service();ck(a.identity()!=oldAgain&&!a.groupView().local.fresh);
    model.refresh(18,a.groupView(),R::Clock::now());ck(model.selection()==0&&model.status()==M::Status::choosePeer);
    ck(model.select(c.identity(),R::Clock::now()));c.requestGroup(0);c.service();model.refresh(18,a.groupView(),R::Clock::now());ck(model.status()==M::Status::empty&&model.selection()==0&&!model.remoteSpectrum().fresh);
    // Every legal group works; membership and fresh frame reset each time.
    for(unsigned group=1;group<=R::maxGroup;++group){
        a.requestGroup(group);b.requestGroup(group);a.service();b.service();auto v=a.groupView();
        ck(v.member&&v.group==group&&v.peers.count==1&&v.peers.entries[0].id==b.identity());
        ck(!registry.readGroup(a.identity(),group==255?1:group+1).member);
    }
    a.reset();b.reset();c.reset();ck(registry.read().count==0);
    // Concurrent independent publishers/readers: no cross-group entries.
    std::atomic<int> errors{0};std::array<std::thread,8> threads;
    for(unsigned i=0;i<threads.size();++i)threads[i]=std::thread([&,i]{
        InstanceSpectrumPublisher p(registry);const unsigned group=1+i%2;p.requestGroup(group);p.service();
        for(unsigned j=0;j<2000;++j){auto v=p.groupView();if(!v.member||v.group!=group||v.local.id!=p.identity())++errors;
            for(unsigned k=0;k<v.peers.count;++k)if(registry.readGroup(v.peers.entries[k].id,3-group).member)++errors;
            if(j%17==0){p.requestGroup(0);p.service();p.requestGroup(group);p.service();}}
    });
    for(auto& t:threads)t.join();
    ck(errors==0&&registry.read().count==0);
    std::cout<<checks<<" checks; 16000 concurrent scoped reads passed\n";
}
