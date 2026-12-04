#pragma once
#include "FineQSketch.h"
#include "FineQBandModel.h"
#include "FineQViewport.h"
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>

namespace synthcat::gui::fineq {
// Single stroke on the full logarithmic fitting grid. Pointer coordinates
// are normalised to the captured viewport; untouched points stay at 0 dB.
class SketchStroke {
public:
    bool begin(const Viewport& view,double range,double x,double y) noexcept {
        clear();
        if(!VerticalRange::valid(range)||!inside(x)||!inside(y))return false;
        viewport=view;vertical=range;active=true;
        last=minimum=maximum=index(x);lastGain=VerticalRange::gain(y,vertical);
        target[last]=lastGain;return true;
    }
    bool append(double x,double y) noexcept {
        if(!active||!std::isfinite(x)||!std::isfinite(y))return false;
        const auto next=index(x);const auto gain=VerticalRange::gain(y,vertical);
        if(next==last)target[next]=gain;
        else {
            // Also supports right-to-left strokes and redrawing a segment.
            const auto lo=std::min(last,next),hi=std::max(last,next);
            for(auto i=lo;i<=hi;++i){
                const double t=(double(i)-double(last))/(double(next)-double(last));
                target[i]=lastGain+(gain-lastGain)*t;
            }
        }
        last=next;lastGain=gain;minimum=std::min(minimum,next);maximum=std::max(maximum,next);
        return true;
    }
    bool finish() noexcept {const bool ok=active&&maximum>minimum;active=false;if(!ok)clear();return ok;}
    void clear() noexcept {target.fill(0.);active=false;last=minimum=maximum=0;lastGain=0.;}
    bool drawing()const noexcept{return active;}
    const SketchFit::Curve& curve()const noexcept{return target;}
private:
    static bool inside(double x) noexcept{return std::isfinite(x)&&x>=0.&&x<=1.;}
    std::size_t index(double x)const noexcept{return std::size_t(std::lround(viewport.toFull(x)*double(SketchFit::points-1)));}
    Viewport viewport;double vertical=30.,lastGain=0.;SketchFit::Curve target{};
    std::size_t last=0,minimum=0,maximum=0;bool active=false;
};

// No JUCE dependency. Single UI owner submits and consumes. Only the newest
// generation may publish; cancellation discards queued and in-flight results.
// A running bounded fit finishes before the next request or destruction.
class SketchWorker {
public:
    struct Completion {std::uint64_t ticket=0;SketchFit fit;};
    SketchWorker():thread([this]{run();}){}
    ~SketchWorker(){ {std::lock_guard<std::mutex> lock(mutex);stop=true;pending.reset();completed.reset();} wake.notify_one();thread.join(); }
    SketchWorker(const SketchWorker&)=delete;SketchWorker& operator=(const SketchWorker&)=delete;
    std::uint64_t submit(const SketchFit::Curve& target,double rate,std::size_t budget=SketchFit::capacity){
        std::lock_guard<std::mutex> lock(mutex);
        const auto ticket=++generation;pending=Request{ticket,target,rate,budget};completed.reset();wake.notify_one();return ticket;
    }
    void cancel(){std::lock_guard<std::mutex> lock(mutex);++generation;pending.reset();completed.reset();}
    bool read(Completion& out){std::lock_guard<std::mutex> lock(mutex);if(!completed)return false;out=*completed;completed.reset();return true;}
private:
    struct Request {std::uint64_t ticket;SketchFit::Curve target;double rate;std::size_t budget;};
    void run(){
        for(;;){
            Request r{};
            {std::unique_lock<std::mutex> lock(mutex);wake.wait(lock,[&]{return stop||pending.has_value();});if(stop)return;r=*pending;pending.reset();}
            auto fit=fitSketch(r.target,r.rate,r.budget);
            {std::lock_guard<std::mutex> lock(mutex);if(stop)return;if(r.ticket==generation)completed=Completion{r.ticket,fit};}
        }
    }
    std::mutex mutex;std::condition_variable wake;bool stop=false;std::uint64_t generation=0;
    std::optional<Request> pending;std::optional<Completion> completed;std::thread thread;
};

struct SketchEdit {State before{},after{};Selection added;bool valid=false;};
inline std::size_t sketchBudget(const State& state,const eq::HostControls& defaults=eq::HostControls{}) noexcept {
    std::size_t available=0;for(unsigned i=0;i<noSlot;++i)if(!occupied(state,i,defaults))++available;
    return std::min(available,SketchFit::capacity);
}
// Add only new, stationary, stereo Bell bands. Reject instead of replacing
// configured/disabled slots, changing phase or partially applying a fit.
inline Result proposeSketch(const State& source,const SketchFit& fit,double rate,unsigned channels,SketchEdit& out,const eq::HostControls& defaults=eq::HostControls{}) noexcept {
    out.valid=false;
    if(!fit.valid||fit.count>fit.capacity||!std::isfinite(rate)||rate<8000.||rate>384000.||(channels!=1&&channels!=2))return Result::invalid;
    if(source.base.phase!=0.f)return Result::unsupported;
    if(fit.count>sketchBudget(source,defaults))return Result::full;
    SketchEdit next;next.before=next.after=source;
    for(std::size_t j=0;j<fit.count;++j){
        const auto& b=fit.bands[j];
        if(!std::isfinite(b.hz)||b.hz<10.||b.hz>std::min(rate*.49,30000.)||!std::isfinite(b.gain)||std::abs(b.gain)>30.||!std::isfinite(b.q)||b.q<.1||b.q>30.)return Result::invalid;
        const auto slot=freeSlot(next.after,next.added,defaults);if(slot==noSlot)return Result::full;
        auto& dst=next.after.base.bands[slot];dst[eq::enabled]=1.f;dst[eq::shape]=0.f;dst[eq::placement]=0.f;dst[eq::dynamic]=0.f;
        dst[eq::hz]=float(b.hz);dst[eq::gain]=float(std::round(b.gain*10.)/10.);dst[eq::q]=float(b.q);
        next.after.nodeModes[slot]=0.f;next.added.set(slot);
    }
    const auto result=validateEdit(next.after,rate,channels);if(result!=Result::ok)return result;
    next.valid=true;out=next;return Result::ok;
}
inline Result commitSketch(State& state,const SketchEdit& edit) noexcept {
    if(!edit.valid)return Result::invalid;
    if(!sameState(state,edit.before))return Result::stale;
    state=edit.after;return Result::ok;
}
}
