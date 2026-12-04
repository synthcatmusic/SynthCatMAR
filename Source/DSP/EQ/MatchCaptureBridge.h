#pragma once
#include "MatchPowerCapture.h"
#include <atomic>
#include <optional>
#include "../LockFreeSnapshot.h"

namespace synthcat::eq::match {
// Single audio producer, single analysis-worker consumer, single UI reader.
// Lifecycle prepare/stop requires a quiescent producer/worker.
class CaptureBridge {
public:
    static constexpr std::size_t points=161, fftSize=8192, capacity=65536;
    using Core=PowerCapture<points>;
    enum class Slot:unsigned { source, reference };
    enum class Input:unsigned { main, auxiliary };
    enum class Status { idle, waiting, capturing, complete, invalid };
    struct Take { Core::Curve power{}; double rate=0,seconds=0; std::uint64_t token=0; Status status=Status::idle; };
    struct Snapshot { std::array<Take,2> takes{}; std::uint64_t command=0; };
    bool prepare(double rate) {
        disable(); reset();
        if(!std::isfinite(rate)||rate<8000||rate>384000)return false;
        Core::Edges edges{};const double top=std::min(20000.,rate*.45);
        const auto frequency=[&](std::size_t i){return 20.*std::exp(double(i)/(points-1)*std::log(top/20.));};
        edges[0]=frequency(0);edges[points]=frequency(points-1);
        for(std::size_t i=1;i<points;++i)edges[i]=std::sqrt(frequency(i-1)*frequency(i));
        if(!core.prepare(rate,fftSize,edges))return false;
        ring.resize(capacity);fs=rate;
        auto old=command.load(std::memory_order_relaxed);
        command.store(nextEpoch(old)|enabled,std::memory_order_release);return true;
    }
    void disable() noexcept {
        auto old=command.load(std::memory_order_acquire);
        while(!command.compare_exchange_weak(old,nextEpoch(old),std::memory_order_acq_rel)){}
    }
    void reset() noexcept {
        // Only after worker and producer are stopped. GUI can still read mailbox.
        write.store(0,std::memory_order_relaxed);readIndex.store(0,std::memory_order_relaxed);
        fault.store(0,std::memory_order_relaxed);terminal.store(0,std::memory_order_relaxed);
        audioToken=workerToken=sent=0;hostNext.reset();core.cancel();view={};publish();
    }
    // Fixed-duration take; actual duration rounded up to whole FFT frames.
    // 1..60 seconds; new requests supersede in-flight takes. No host parameters.
    std::uint64_t request(Slot slot,Input input,unsigned seconds) noexcept {
        if(unsigned(slot)>1||unsigned(input)>1||seconds<1||seconds>60)return 0;
        auto old=command.load(std::memory_order_acquire);
        if(!(old&enabled))return 0;
        auto value=nextEpoch(old)|enabled|(std::uint64_t(unsigned(slot))<<7)|(std::uint64_t(unsigned(input))<<8)|seconds;
        return command.compare_exchange_strong(old,value,std::memory_order_acq_rel)?value:0;
    }
    void cancel() noexcept {
        auto old=command.load(std::memory_order_acquire);
        if(old&enabled)command.compare_exchange_strong(old,nextEpoch(old)|enabled,std::memory_order_acq_rel);
    }
    bool requested() const noexcept {const auto c=command.load(std::memory_order_acquire);return active(c)&&terminal.load(std::memory_order_acquire)!=c;}
    std::uint64_t currentCommand() const noexcept {return command.load(std::memory_order_acquire);}
    bool readSnapshot(Snapshot& out) noexcept {return mailbox.read(out);}
    // Called at the beginning of processBlock, before any processing. No allocations,
    // locks, FFT or waits. A missing input, queue overrun or known seek invalidates.
    void audio(const float* l,const float* r,const float* auxL,const float* auxR,std::uint32_t count,
               bool offline=false,bool playing=true,std::optional<std::int64_t> hostPosition={}) noexcept {
        const auto token=command.load(std::memory_order_acquire);
        if(!active(token)||terminal.load(std::memory_order_acquire)==token)return;
        if(audioToken!=token){audioToken=token;sent=0;hostNext.reset();}
        const auto target=targetSamples(token);
        if(sent>=target||fault.load(std::memory_order_acquire)==token||!count)return;
        if(offline||(!playing&&sent)){fault.store(token,std::memory_order_release);return;}
        if(!playing)return; // armed while transport stopped
        if(token&auxiliaryBit){l=auxL;r=auxR;}
        if(!l||(sent&&stereo!=(r!=nullptr))||(hostPosition&&hostNext&&*hostPosition!=*hostNext)) {fault.store(token,std::memory_order_release);return;}
        if(hostPosition&&*hostPosition>std::numeric_limits<std::int64_t>::max()-count){fault.store(token,std::memory_order_release);return;}
        stereo=r!=nullptr;
        hostNext=hostPosition?std::optional<std::int64_t>(*hostPosition+count):std::nullopt;
        const auto n=std::uint32_t(std::min<std::uint64_t>(count,target-sent));
        const auto head=write.load(std::memory_order_relaxed);
        if(n>capacity-(head-readIndex.load(std::memory_order_acquire))){fault.store(token,std::memory_order_release);return;}
        for(std::uint32_t i=0;i<n;++i)ring[(head+i)&(capacity-1)]={token,sent+i,l[i],r?r[i]:l[i]};
        sent+=n;write.store(head+n,std::memory_order_release);
    }
    // Call on existing analysis worker; bounded drain, no interaction with display FFT.
    bool service() noexcept {
        const auto token=command.load(std::memory_order_acquire);
        if(token!=workerToken){
            if(active(workerToken)){auto& old=view.takes[slotOf(workerToken)];if(old.status==Status::waiting||old.status==Status::capturing)old.status=Status::invalid;}
            workerToken=token;core.cancel();received=0;view.command=token;
            if(active(token)){auto& take=view.takes[slotOf(token)];take={};take.token=token;take.rate=fs;take.status=core.start()?Status::waiting:Status::invalid;}
            publish();
        }
        auto& take=view.takes[slotOf(token)];
        auto live=[&]{return active(token)&&(take.status==Status::waiting||take.status==Status::capturing);};
        if(live()&&fault.load(std::memory_order_acquire)==token){take.status=Status::invalid;terminal.store(token,std::memory_order_release);core.cancel();publish();}
        auto tail=readIndex.load(std::memory_order_relaxed);const auto head=write.load(std::memory_order_acquire);
        const bool processed=head!=tail;
        const auto end=tail+std::min<std::uint32_t>(head-tail,2048);
        std::array<float,256> l{},r{};
        while(tail!=end){
            const auto first=ring[tail&(capacity-1)];
            if(!live()||first.token!=token){++tail;continue;}
            std::size_t n=0;
            while(tail!=end&&n<l.size()){
                const auto& s=ring[tail&(capacity-1)];
                if(s.token!=token||s.position!=first.position+n)break;
                l[n]=s.l;r[n]=s.r;++n;++tail;
            }
            if(first.position!=received||!core.push(first.position,l.data(),r.data(),n)){take.status=Status::invalid;terminal.store(token,std::memory_order_release);core.cancel();publish();continue;}
            received+=n;take.status=Status::capturing;take.seconds=core.seconds();
            if(received==targetSamples(token)){
                if(fault.load(std::memory_order_acquire)!=token&&core.finish()&&core.read(take.power))take.status=Status::complete;
                else take.status=Status::invalid;
                terminal.store(token,std::memory_order_release);publish();
            }
        }
        readIndex.store(tail,std::memory_order_release);
        if(live()&&take.status==Status::capturing&&processed)publish();
        return write.load(std::memory_order_acquire)!=tail;
    }
private:
    struct Sample {std::uint64_t token,position;float l,r;};
    static constexpr std::uint64_t enabled=512,auxiliaryBit=256,mask=1023;
    static std::uint64_t nextEpoch(std::uint64_t c) noexcept {return (c&~mask)+mask+1;}
    static bool active(std::uint64_t c) noexcept {return (c&enabled)&&(c&127);}
    static unsigned slotOf(std::uint64_t c) noexcept {return unsigned((c>>7)&1);}
    std::uint64_t targetSamples(std::uint64_t c) const noexcept {return std::uint64_t(std::ceil(fs*double(c&127)/fftSize))*fftSize;}
    void publish() noexcept {mailbox.beginWrite()=view;mailbox.publish();}
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free&&std::atomic<std::uint32_t>::is_always_lock_free,"capture atomics must be lock-free");
    Core core;std::vector<Sample> ring;double fs=0;
    std::atomic<std::uint64_t> command{0},fault{0},terminal{0};
    alignas(64) std::atomic<std::uint32_t> write{0},readIndex{0};
    std::uint64_t audioToken=0,sent=0,workerToken=0,received=0;
    std::optional<std::int64_t> hostNext;bool stereo=false;
    Snapshot view{};synthcat::dsp::TripleBuffer<Snapshot> mailbox;
};
}
