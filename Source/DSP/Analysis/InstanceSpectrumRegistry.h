#pragma once
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <utility>

namespace synthcat::dsp {
// In-process, non-audio-thread service. Registry must outlive all leases.
// A lease belongs to one processor, never to its editor. Caller serializes
// lease moves/destruction with its own producers. No host pointers or audio.
class InstanceSpectrumRegistry final {
public:
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    using Id=std::uint64_t;
    static constexpr unsigned capacity=64, points=128, maxGroup=255;
    static constexpr auto freshness=std::chrono::milliseconds(500);
    // Fixed physical grid; bins above the producer's Nyquist are unavailable.
    static double frequency(unsigned i) noexcept {
        return 20.*std::pow(1000.,double(i)/(points-1));
    }
    struct Spectrum {
        double sampleRate=0.;
        unsigned fftSize=0; // 0 = unspecified legacy producer
        std::array<float,points> db{}; // peak-amplitude dBFS, stereo mean power
    };
    struct Entry {
        Id id=0, epoch=0, sequence=0;
        Time captured{};
        Spectrum spectrum{};
        bool fresh=false;
    };
    struct Snapshot {std::array<Entry,capacity> entries{};unsigned count=0;};
    struct GroupView {unsigned group=0;Entry local{};Snapshot peers{};bool member=false;};
private:
    struct Slot {Entry entry{};unsigned group=0;bool hasFrame=false;};
    std::mutex mutex;
    std::array<Slot,capacity> slots{};
    Id next=1;
    Slot* find(Id id) noexcept {
        if(id!=0)for(auto& s:slots)if(s.entry.id==id)return &s;
        return nullptr;
    }
    void remove(Id id){std::lock_guard<std::mutex> lock(mutex);if(auto* s=find(id))*s={};}
    Id restart(Id id){
        std::lock_guard<std::mutex> lock(mutex);
        auto* s=find(id);
        if(!s||s->entry.epoch==std::numeric_limits<Id>::max())return 0;
        const auto epoch=s->entry.epoch+1;
        const auto group=s->group;
        *s={};s->group=group;s->entry.id=id;s->entry.epoch=epoch;return epoch;
    }
    bool write(Id id,Id epoch,Id sequence,const Spectrum& frame,Time captured){
        if(epoch==0||sequence==0||!std::isfinite(frame.sampleRate)||frame.sampleRate<8000.||frame.sampleRate>384000.)return false;
        for(float db:frame.db)if(!std::isfinite(db)||db< -160.f||db>60.f)return false;
        std::lock_guard<std::mutex> lock(mutex);
        auto* s=find(id);
        if(!s||s->entry.epoch!=epoch||sequence<=s->entry.sequence||captured>Clock::now()
            ||(s->hasFrame&&captured<s->entry.captured))return false;
        s->entry.sequence=sequence;s->entry.captured=captured;s->entry.spectrum=frame;s->hasFrame=true;
        return true;
    }
public:
    class Lease final {
    public:
        Lease()=default;
        ~Lease(){reset();}
        Lease(const Lease&)=delete;Lease& operator=(const Lease&)=delete;
        Lease(Lease&& other) noexcept:owner(other.owner),identity(other.identity){other.owner=nullptr;other.identity=0;}
        Lease& operator=(Lease&& other){if(this!=&other){reset();owner=other.owner;identity=other.identity;other.owner=nullptr;other.identity=0;}return *this;}
        Id id() const noexcept{return identity;}
        explicit operator bool() const noexcept{return owner!=nullptr;}
        void reset(){if(owner)owner->remove(identity);owner=nullptr;identity=0;}
        Id beginStream(){return owner?owner->restart(identity):0;}
        bool publish(Id epoch,Id sequence,const Spectrum& frame,Time captured){return owner&&owner->write(identity,epoch,sequence,frame,captured);}
    private:
        friend class InstanceSpectrumRegistry;
        Lease(InstanceSpectrumRegistry* r,Id id):owner(r),identity(id){}
        InstanceSpectrumRegistry* owner=nullptr;Id identity=0;
    };
    Lease join(unsigned group=1){
        if(group==0||group>maxGroup)return {};
        std::lock_guard<std::mutex> lock(mutex);
        if(next==0)return {};
        for(auto& s:slots)if(s.entry.id==0){s={};s.group=group;s.entry.id=next++;return Lease(this,s.entry.id);}
        return {};
    }
    // Group-scoped production read. Verify the requesting membership under
    // the same lock as the local and remote snapshot copies.
    GroupView readGroup(Id requester,unsigned group){
        std::lock_guard<std::mutex> lock(mutex);
        GroupView out;
        const auto* local=find(requester);
        if(!local||group==0||local->group!=group)return out;
        const auto now=Clock::now();out.group=group;out.member=true;
        out.local=visible(*local,now);
        for(const auto& s:slots)if(s.entry.id!=0&&s.entry.id!=requester&&s.group==group)
            out.peers.entries[out.peers.count++]=visible(s,now);
        return out;
    }
    // Unscoped enumeration is for internal tests/diagnostics only.
    // Enumerate all live registrations, but never expose old/future payload.
    // exclude is the requesting instance; default 0 includes every instance.
    Snapshot read(Id exclude=0){
        std::lock_guard<std::mutex> lock(mutex);
        const auto now=Clock::now();Snapshot out;
        for(const auto& s:slots)if(s.entry.id!=0&&s.entry.id!=exclude){
            out.entries[out.count++]=visible(s,now);
        }
        return out;
    }
private:
    static Entry visible(const Slot& s,Time now) noexcept {
        Entry out;out.id=s.entry.id;out.epoch=s.entry.epoch;
        if(s.hasFrame&&now>=s.entry.captured&&s.entry.captured>=now-freshness){out=s.entry;out.fresh=true;}
        return out;
    }
};
} // namespace synthcat::dsp
