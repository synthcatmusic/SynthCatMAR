#pragma once
#include "LiveFixedLatencyEQBridge.h"

namespace synthcat::eq {
// 8.9d.2 experimental fast path: static Bell/shelves, fixed topology, no
// spectral stage. One producer and one audio owner; prepare/destruct stopped.
// Targets are designed on producer; audio interpolates positive TPT g,k and
// output mix. Intermediate responses need not equal an RBJ design. No claim
// of arbitrary time-varying stability or phase-linear transitions.
class InteractiveMinimumEQBridge {
    struct Params {
        double g=0.,k=1.,m0=1.,m1=0.,m2=0.;
        bool operator==(const Params& b) const noexcept {return g==b.g&&k==b.k&&m0==b.m0&&m1==b.m1&&m2==b.m2;}
        Params blend(const Params& b,double t) const noexcept {
            return {g+(b.g-g)*t,k+(b.k-k)*t,m0+(b.m0-m0)*t,m1+(b.m1-m1)*t,m2+(b.m2-m2)*t};
        }
    };
    struct Lane {double s1=0.,s2=0.;};
    struct Band {
        Params start{},now{},goal{};
        std::array<Lane,2> lanes{};
        unsigned elapsed=0;
        double a1=1.,a2=0.,a3=0.;
        void coefficients() noexcept {a1=1./(1.+now.g*(now.g+now.k));a2=now.g*a1;a3=now.g*a2;}
        void init(Params p,unsigned duration) noexcept {start=now=goal=p;elapsed=duration;lanes={};coefficients();}
        void target(Params p,unsigned duration) noexcept {if(p==goal)return;start=now;goal=p;elapsed=0;if(now==goal)elapsed=duration;}
        void advance(unsigned duration) noexcept {
            if(elapsed>=duration)return;
            ++elapsed;now=elapsed==duration?goal:start.blend(goal,double(elapsed)/duration);coefficients();
        }
        double run(unsigned c,double x) noexcept {
            auto& s=lanes[c];const double v3=x-s.s2,v1=a1*s.s1+a2*v3,v2=s.s2+a2*s.s1+a3*v3;
            const double n1=2.*v1-s.s1,n2=2.*v2-s.s2;
            const double y=now.m0==1.&&now.m1==0.&&now.m2==0.?x:now.m0*x+now.m1*v1+now.m2*v2;
            if(!std::isfinite(y)||!std::isfinite(n1)||!std::isfinite(n2)){s={};return 0.;}
            s.s1=std::abs(n1)<1.e-100?0.:n1;s.s2=std::abs(n2)<1.e-100?0.:n2;return y;
        }
        void process(StereoFrame& x,Placement p,unsigned ch) noexcept {
            if(ch==1){x.left=run(0,x.left);return;}
            switch(p){case Placement::stereo:x.left=run(0,x.left);x.right=run(1,x.right);break;
            case Placement::left:x.left=run(0,x.left);break;case Placement::right:x.right=run(0,x.right);break;
            case Placement::mid:{const double m=.5*x.left+.5*x.right,d=run(0,m)-m;x.left+=d;x.right+=d;break;}
            case Placement::side:{const double s=.5*x.left-.5*x.right,d=run(0,s)-s;x.left+=d;x.right-=d;break;}}
            if(!std::isfinite(x.left)||!std::isfinite(x.right)){lanes={};x={};}
        }
    };
    struct Frame {std::array<Params,slotCount> coeff{};std::uint64_t revision=0;};
    static constexpr unsigned count=4,none=count;
    std::array<Frame,count> messages{};
    std::array<std::atomic<bool>,count> free{};
    std::atomic<unsigned> pending{none};
    std::atomic<std::uint64_t> applied{0},adopted{0};
    std::uint64_t nextRevision=0,audioRevision=0;
    SlotConfiguration topology{};
    std::array<Band,slotCount> bands{};
    std::array<unsigned,slotCount> active{};
    std::array<std::vector<float>,2> padding{};
    unsigned width=0,activeCount=0,budget=0,cursor=0,ramp=1,remaining=0;
    double rate=0.;
    static bool supported(SlotShape s) noexcept {return s==SlotShape::bell||s==SlotShape::lowShelf||s==SlotShape::highShelf;}
    static bool make(double fs,unsigned ch,const FixedEQConfiguration& c,Frame& f) noexcept {
        if(c.mode!=HostEQMode::minimum||c.spectralEnabled)return false;
        std::array<bool,slotCount> seen{};
        for(auto id:c.eq.audio.order){if(id>=slotCount||seen[id])return false;seen[id]=true;}
        for(unsigned id=0;id<slotCount;++id){const auto& s=c.eq.audio.slots[id];const auto& d=c.eq.dynamics[id];
            // Deliberately narrow fast path, including disabled stored shapes.
            if(!supported(s.shape)||d.enabled||!validDynamicSettings(d.detector)||!validAdaptiveSettings(d.adaptive)||!validKeySource(d.source)||
               static_cast<unsigned>(s.placement)>4||(ch==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)||
               !std::isfinite(s.order)||s.order<1.||s.order>16.)return false;
            const auto shape=s.shape==SlotShape::bell?Shape::bell:s.shape==SlotShape::lowShelf?Shape::lowShelf:Shape::highShelf;
            Coeff check;if(!design(fs,{shape,s.hz,s.gainDb,s.q,s.shelfSlope},check))return false;
            const double A=std::pow(10.,s.gainDb/40.),A2=A*A;
            Params p;p.g=std::tan(3.14159265358979323846*effectiveHz(fs,s.hz)/fs);p.k=1./(s.q*A);p.m1=p.k*(A2-1.);
            if(s.shape!=SlotShape::bell){p.k=std::sqrt((A+1./A)*(1./s.shelfSlope-1.)+2.);
                if(s.shape==SlotShape::lowShelf){p.g/=std::sqrt(A);p.m1=p.k*(A-1.);p.m2=A2-1.;}
                else{p.g*=std::sqrt(A);p.m0=A2;p.m1=p.k*(1.-A)*A;p.m2=1.-A2;}}
            f.coeff[id]=p;
        }return true;
    }
    bool sameTopology(const SlotConfiguration& c) const noexcept {
        if(c.order!=topology.order)return false;
        for(unsigned id=0;id<slotCount;++id){const auto& a=topology.slots[id];const auto& b=c.slots[id];if(a.enabled!=b.enabled||a.shape!=b.shape||a.placement!=b.placement)return false;}
        return true;
    }
    void release(unsigned i) noexcept{free[i].store(true,std::memory_order_release);}
    void poll() noexcept {
        const auto id=pending.exchange(none,std::memory_order_acq_rel);if(id==none)return;
        audioRevision=messages[id].revision;
        remaining=0;for(unsigned i=0;i<activeCount;++i){const auto b=active[i];bands[b].target(messages[id].coeff[b],ramp);remaining=std::max(remaining,ramp-bands[b].elapsed);}
        release(id);adopted.store(audioRevision,std::memory_order_release);
        if(!remaining)applied.store(audioRevision,std::memory_order_release);
    }
public:
    enum class Submit {accepted,busy,invalid,structural};
    static_assert(std::atomic<unsigned>::is_always_lock_free&&std::atomic<bool>::is_always_lock_free&&std::atomic<std::uint64_t>::is_always_lock_free);
    bool prepare(double fs,unsigned ch,unsigned reserved,const FixedEQConfiguration& c) noexcept {
        Frame f;if(!std::isfinite(fs)||fs<8000.||fs>384000.||(ch!=1&&ch!=2)||reserved>LiveFixedLatencyEQBridge::maxBudget||!make(fs,ch,c,f))return false;
        std::array<std::vector<float>,2> p;try{for(unsigned i=0;i<ch;++i)p[i].assign(reserved,0.f);}catch(...){return false;}
        padding=std::move(p);topology=c.eq.audio;rate=fs;width=ch;budget=reserved;cursor=0;
        ramp=std::max(1u,static_cast<unsigned>(std::llround(fs*.005)));remaining=0;activeCount=0;
        for(auto id:topology.order)if(topology.slots[id].enabled){active[activeCount++]=id;bands[id].init(f.coeff[id],ramp);}
        pending.store(none,std::memory_order_relaxed);for(auto& x:free)x.store(true,std::memory_order_relaxed);
        nextRevision=audioRevision=1;adopted.store(1,std::memory_order_relaxed);applied.store(1,std::memory_order_relaxed);return true;
    }
    Submit submit(const FixedEQConfiguration& c) noexcept {
        if(!width)return Submit::invalid;
        if(c.mode!=HostEQMode::minimum||c.spectralEnabled||!sameTopology(c.eq.audio))return Submit::structural;
        for(const auto& d:c.eq.dynamics)if(d.enabled)return Submit::structural;
        Frame f;if(!make(rate,width,c,f))return Submit::invalid;
        unsigned id=none;for(unsigned i=0;i<count;++i){bool expected=true;if(free[i].compare_exchange_strong(expected,false,std::memory_order_acquire,std::memory_order_relaxed)){id=i;break;}}
        if(id==none)return Submit::busy;
        f.revision=++nextRevision;messages[id]=f;
        const auto old=pending.exchange(id,std::memory_order_acq_rel);if(old!=none)release(old);return Submit::accepted;
    }
    unsigned latencySamples() const noexcept{return budget;}
    unsigned rampFrames() const noexcept{return ramp;}
    std::uint64_t adoptedRevision() const noexcept{return adopted.load(std::memory_order_acquire);}
    // Coefficients have reached their target, NOT the delayed output timeline.
    std::uint64_t appliedRevision() const noexcept{return applied.load(std::memory_order_acquire);}
    void reset() noexcept {for(auto& b:bands)b.lanes={};for(auto& p:padding)std::fill(p.begin(),p.end(),0.f);cursor=0;}
    bool process(float* const* p,int ch,int n) noexcept {
        if(!width||ch!=static_cast<int>(width)||n<0)return false;
        if(!n)return true;
        if(!p||!p[0]||(width==2&&(!p[1]||p[0]==p[1])))return false;
        for(int off=0;off<n;){poll();const int k=std::min(n-off,64);
            for(int i=off;i<off+k;++i){StereoFrame x{std::isfinite(p[0][i])?p[0][i]:0.,width==2&&std::isfinite(p[1][i])?p[1][i]:0.};
                for(unsigned pos=0;pos<activeCount;++pos){const auto id=active[pos];auto& b=bands[id];b.advance(ramp);b.process(x,topology.slots[id].placement,width);}
                if(remaining&&!--remaining)applied.store(audioRevision,std::memory_order_release);
                p[0][i]=toFloat(x.left);if(width==2)p[1][i]=toFloat(x.right);
                if(budget){for(unsigned c=0;c<width;++c)std::swap(p[c][i],padding[c][cursor]);if(++cursor==budget)cursor=0;}
            }off+=k;
        }return true;
    }
private:
    static float toFloat(double x) noexcept {return std::isfinite(x)&&std::abs(x)<=std::numeric_limits<float>::max()?static_cast<float>(x):0.f;}
};
}
