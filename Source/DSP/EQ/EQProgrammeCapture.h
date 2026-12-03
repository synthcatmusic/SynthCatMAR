#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
namespace synthcat::eq {
struct EQProgrammeFrame {
    static constexpr unsigned size=4096;
    std::uint64_t epoch=0,endSample=0,captureToken=0;
    double rate=0.;unsigned channels=0;
    std::array<std::array<float,size>,2> input{},output{};
};
// One audio owner (prepare/reset quiescent or audio owner), one UI reader.
// Direct slot writes; no FFT, allocation, locks or frame copies on audio.
class EQProgrammeCapture {
    static_assert(std::atomic<unsigned>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free);
    static constexpr unsigned dirty=4,mask=3;
public:
    static constexpr unsigned maxDelay=20992,maxBlock=2048;
    bool prepare(double sr,unsigned ch,unsigned latency) noexcept {
        width=0;reset();
        if(!std::isfinite(sr)||sr<8000.||sr>384000.||(ch!=1&&ch!=2)||latency>maxDelay)return false;
        rate=sr;width=ch;delay=latency;period=std::max(EQProgrammeFrame::size,static_cast<unsigned>(std::ceil(sr/30.)));return true;
    }
    void reset() noexcept {clock=0;pos=0;fill=0;skip=0;pending=0;validStart=0;generation.fetch_add(1,std::memory_order_release);}
    std::uint64_t epoch() const noexcept{return generation.load(std::memory_order_acquire);}
    // Message-thread request; never touches audio-owned history. Each toggle
    // gets a distinct token, including off/on between two audio callbacks.
    void setEnabled(bool enabled) noexcept {
        auto old=request.load(std::memory_order_relaxed);
        while(bool(old&1u)!=enabled&&!request.compare_exchange_weak(old,old+1,std::memory_order_release,std::memory_order_relaxed)){}
    }
    std::uint64_t token() const noexcept{return request.load(std::memory_order_acquire);}
    bool before(float* const* p,int ch,int n) noexcept {
        const auto next=token();
        if(next!=adopted){reset();adopted=next;}
        pending=0;
        if(!(adopted&1u))return false;
        if(!width||ch!=static_cast<int>(width)||n<=0||n>static_cast<int>(maxBlock)||!p||!p[0]||(width==2&&(!p[1]||p[0]==p[1])))return false;
        validStart=static_cast<unsigned>(std::min<std::uint64_t>(n,clock<delay?delay-clock:0));
        for(int i=0;i<n;++i){for(unsigned c=0;c<width;++c){const float x=clean(p[c][i]);aligned[c][static_cast<unsigned>(i)]=delay?(clock>=delay?history[c][pos]:0.f):x;if(delay)history[c][pos]=x;}
            if(delay&&++pos==delay)pos=0;
            ++clock;
        }
        pending=static_cast<unsigned>(n);return true;
    }
    bool after(float* const* p,int ch,int n) noexcept {
        if(!pending||n!=static_cast<int>(pending)||ch!=static_cast<int>(width)||!p||!p[0]||(width==2&&(!p[1]||p[0]==p[1]))){reset();return false;}
        for(unsigned i=validStart;i<pending;++i){if(skip){--skip;continue;}auto& f=slots[writer];
            for(unsigned c=0;c<width;++c){f.input[c][fill]=aligned[c][i];f.output[c][fill]=clean(p[c][i]);}
            if(++fill==EQProgrammeFrame::size){f.channels=width;f.rate=rate;f.epoch=epoch();f.captureToken=adopted;f.endSample=clock-pending+i+1;writer=middle.exchange(writer|dirty,std::memory_order_acq_rel)&mask;fill=0;skip=period-EQProgrammeFrame::size;}
        }
        pending=0;return true;
    }
    bool read(EQProgrammeFrame& out) noexcept {
        const auto wanted=token();
        if(!(wanted&1u)||!(middle.load(std::memory_order_acquire)&dirty))return false;
        reader=middle.exchange(reader,std::memory_order_acq_rel)&mask;
        out=slots[reader];return out.epoch==epoch()&&out.captureToken==wanted&&wanted==token();
    }
private:
    static float clean(float v) noexcept{return std::isfinite(v)?v:0.f;}
    std::array<EQProgrammeFrame,3> slots{};
    std::array<std::array<float,maxDelay>,2> history{};
    std::array<std::array<float,maxBlock>,2> aligned{};
    std::atomic<unsigned> middle{1};std::atomic<std::uint64_t> generation{0},request{1};
    std::uint64_t adopted=1;
    unsigned writer=2,reader=0,width=0,delay=0,period=0,pos=0,fill=0,skip=0,pending=0,validStart=0;
    std::uint64_t clock=0;double rate=0.;
};
}
