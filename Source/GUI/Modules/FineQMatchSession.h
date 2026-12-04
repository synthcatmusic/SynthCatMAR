#pragma once
#include "FineQMatch.h"
#include "FineQBandModel.h"
#include "../../DSP/EQ/MatchCaptureBridge.h"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <optional>

namespace synthcat::gui::fineq {
using MatchBridge=eq::match::CaptureBridge;
struct MatchRequest {
    MatchProfile source{},reference{};
    State before{};
    eq::HostControls defaults{};
    std::uint64_t command=0,sourceToken=0,referenceToken=0;
    unsigned channels=0;
    float bypass=0;
    double strength=1.;
    std::size_t budget=0;
};
struct MatchProposal {
    MatchRequest request{};
    State after{};
    Selection added{};
    MatchFit fit{};
    MatchGain predictedGain{};
    Result result=Result::invalid;
};
inline std::size_t matchBudget(const State& state,const eq::HostControls& defaults) noexcept {
    std::size_t count=0;
    for(unsigned i=0;i<noSlot;++i)if(!occupied(state,i,defaults))++count;
    return std::min(count,MatchFit::capacity);
}
inline bool matchCaptureCurrent(const MatchRequest& r,const MatchBridge::Snapshot& snapshot,std::uint64_t command) noexcept {
    using Status=MatchBridge::Status;
    const auto& a=snapshot.takes[0];const auto& b=snapshot.takes[1];
    return command!=0&&command==r.command&&snapshot.command==command&&
        a.status==Status::complete&&b.status==Status::complete&&a.token!=0&&b.token!=0&&a.token==r.sourceToken&&b.token==r.referenceToken&&
        a.rate==r.source.rate&&b.rate==r.reference.rate&&a.power==r.source.power&&b.power==r.reference.power;
}
inline Result makeMatchRequest(const MatchBridge::Snapshot& snapshot,std::uint64_t command,const State& state,float bypass,
                               double rate,unsigned channels,double strength,std::size_t limit,const eq::HostControls& defaults,MatchRequest& out) noexcept {
    out={};
    if(!matchRate(rate)||(channels!=1&&channels!=2)||!std::isfinite(strength)||strength<0.||strength>1.||limit>MatchFit::capacity||
       (bypass!=0.f&&bypass!=1.f))return Result::invalid;
    if(state.base.phase!=0.f||bypass!=0.f)return Result::unsupported;
    MatchRequest r;
    r.source={snapshot.takes[0].rate,snapshot.takes[0].power};r.reference={snapshot.takes[1].rate,snapshot.takes[1].power};
    r.command=command;r.sourceToken=snapshot.takes[0].token;r.referenceToken=snapshot.takes[1].token;
    if(!matchCaptureCurrent(r,snapshot,command)||r.source.rate!=rate||r.reference.rate!=rate||
       !validMatchProfile(r.source)||!validMatchProfile(r.reference))return Result::stale;
    const auto valid=validateEdit(state,rate,channels);if(valid!=Result::ok)return valid;
    r.before=state;r.defaults=defaults;r.channels=channels;r.bypass=bypass;r.strength=strength;
    r.budget=std::min(limit,matchBudget(state,defaults));
    out=r;return Result::ok;
}
// Never overwrite even disabled configured bands. Fit only stationary stereo
// filters; use precisely the host-visible shape, gain and float geometry.
inline Result proposeMatchBands(const MatchRequest& r,const MatchFit& fit,State& after,Selection& added,MatchFit& actual) noexcept {
    added.reset();actual={};after=r.before;
    if(!fit.valid||fit.count>fit.capacity||fit.count>r.budget||!matchRate(r.source.rate))return Result::invalid;
    if(r.before.base.phase!=0.f||r.bypass!=0.f)return Result::unsupported;
    if(fit.count>matchBudget(r.before,r.defaults))return Result::full;
    State next=r.before;Selection slots;MatchFit applied=fit;applied.response={};
    for(std::size_t j=0;j<fit.count;++j){
        const auto& b=fit.bands[j];eq::SlotShape shape;
        switch(b.shape){case eq::Shape::bell:shape=eq::SlotShape::bell;break;case eq::Shape::lowShelf:shape=eq::SlotShape::lowShelf;break;case eq::Shape::highShelf:shape=eq::SlotShape::highShelf;break;default:return Result::unsupported;}
        if(!std::isfinite(b.hz)||b.hz<20.||b.hz>std::min(20000.,r.source.rate*.45)+1.e-8||!std::isfinite(b.gainDb)||std::abs(b.gainDb)>12.||
           !std::isfinite(b.q)||b.q<.1||b.q>30.||b.shelfSlope!=1.)return Result::invalid;
        const auto i=freeSlot(next,slots,r.defaults);if(i==noSlot)return Result::full;
        auto& dst=next.base.bands[i];dst[eq::enabled]=1.f;dst[eq::shape]=float(shape);dst[eq::placement]=0.f;
        dst[eq::dynamic]=0.f;dst[eq::hz]=float(b.hz);dst[eq::gain]=float(std::round(b.gainDb*10.)/10.);
        dst[eq::q]=float(b.q);dst[eq::shelf]=1.f;dst[eq::order]=2.f;dst[eq::autoThreshold]=0.f;dst[eq::autoTiming]=0.f;
        next.nodeModes[i]=0.f;slots.set(i);
        auto& realised=applied.bands[j];realised.hz=dst[eq::hz];realised.gainDb=dst[eq::gain];realised.q=dst[eq::q];
        MatchProfile::Curve curve{};if(!matchBandResponse(r.source.rate,realised,curve))return Result::invalid;
        for(std::size_t k=0;k<curve.size();++k)applied.response[k]+=curve[k];
    }
    for(double d:applied.response)if(!std::isfinite(d)||std::abs(d)>18.)return Result::invalid;
    const auto result=validateEdit(next,r.source.rate,r.channels);if(result!=Result::ok)return result;
    after=next;added=slots;actual=applied;return Result::ok;
}
// This is an additive fit of raw captured input, not a model of arbitrary
// preceding modules, existing filters or the actual mastering-chain output.
inline MatchProposal calculateMatch(const MatchRequest& r) noexcept {
    MatchProposal p;p.request=r;p.after=r.before;
    const auto target=buildMatchTarget(r.source,r.reference,r.strength);
    if(!target.valid)return p;
    const auto fit=fitMatch(target,r.budget);
    p.result=proposeMatchBands(r,fit,p.after,p.added,p.fit);
    if(p.result!=Result::ok)return p;
    double weight=0.;for(double w:target.weight)weight+=w;
    if(weight<=0.){p.result=Result::invalid;return p;}
    p.fit.rms=std::sqrt(matchCost(target,p.fit.response)/weight);
    if(p.fit.rms>fit.initialRms+1.e-9){p.result=Result::invalid;return p;}
    p.predictedGain=estimateMatchGain(r.source,p.fit.response);
    return p;
}
// Single message-thread owner. Computation never executes on audio thread,
// and cancellation/supersession prevents stale completion publication.
class MatchWorker {
public:
    struct Completion {std::uint64_t ticket=0;MatchProposal proposal{};};
    MatchWorker():thread([this]{run();}){}
    ~MatchWorker(){ {std::lock_guard<std::mutex> lock(mutex);stop=true;pending.reset();completed.reset();}wake.notify_one();thread.join(); }
    MatchWorker(const MatchWorker&)=delete;MatchWorker& operator=(const MatchWorker&)=delete;
    std::uint64_t submit(const MatchRequest& request){
        std::lock_guard<std::mutex> lock(mutex);const auto ticket=++generation;
        pending=Job{ticket,request};completed.reset();wake.notify_one();return ticket;
    }
    void cancel(){std::lock_guard<std::mutex> lock(mutex);++generation;pending.reset();completed.reset();}
    bool read(Completion& out){std::lock_guard<std::mutex> lock(mutex);if(!completed)return false;out=*completed;completed.reset();return true;}
private:
    struct Job{std::uint64_t ticket=0;MatchRequest request{};};
    void run(){
        for(;;){Job job;
            {std::unique_lock<std::mutex> lock(mutex);wake.wait(lock,[&]{return stop||pending.has_value();});if(stop)return;job=*pending;pending.reset();}
            auto p=calculateMatch(job.request);
            {std::lock_guard<std::mutex> lock(mutex);if(stop)return;if(job.ticket==generation)completed=Completion{job.ticket,p};}
        }
    }
    std::mutex mutex;std::condition_variable wake;bool stop=false;std::uint64_t generation=0;
    std::optional<Job> pending;std::optional<Completion> completed;std::thread thread;
};
}
