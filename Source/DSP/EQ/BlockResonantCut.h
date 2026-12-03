#pragma once
#include "CompactFractionalCut.h"
#include "PackedStereoKernel.h"
#if SMT_EQ_PACKED_SSE2
#include <limits>
#endif
namespace synthcat::eq {
inline constexpr unsigned eqBlockCapacity=256;
// Section-major planar processing: coefficients and recursive state stay local
// throughout a block. Same recurrence, finite recovery and state floor as Section.
#if SMT_EQ_PACKED_SSE2
struct alignas(16) EqVectorFrame { __m128d v; };
#endif
class BlockCutSection {
    Coeff c{}; double s1=0.,s2=0.;
public:
    void set(Coeff d) noexcept {c=d;reset();}
    void reset() noexcept {s1=s2=0.;}
    bool matches(const BlockCutSection& r) const noexcept {return c.b0==r.c.b0&&c.b1==r.c.b1&&c.b2==r.c.b2&&c.a1==r.c.a1&&c.a2==r.c.a2;}
    void processBlock(double* x,unsigned n) noexcept {
        double z1=s1,z2=s2;const auto d=c;
        // Bound each 32-frame sub-block before removing finite checks. With
        // |coefficients| <= 8 and input/state <= 1e100, the absolute state
        // bound grows by at most 128 per step, far below DBL_MAX over 32.
        const bool bounded=std::max({std::abs(d.b0),std::abs(d.b1),std::abs(d.b2),std::abs(d.a1),std::abs(d.a2)})<=8.;
        for(unsigned off=0;off<n;){const unsigned end=std::min(n,off+32u);
            bool safe=bounded&&std::abs(z1)<=1e100&&std::abs(z2)<=1e100;
            for(unsigned i=off;i<end;++i)safe=safe&&(std::abs(x[i])<=1e100);
            if(safe){
                for(unsigned i=off;i<end;++i){const double v=x[i];const double y=d.b0*v+z1,t1=d.b1*v-d.a1*y+z2,t2=d.b2*v-d.a2*y;
                    z1=std::abs(t1)<1e-100?0.:t1;z2=std::abs(t2)<1e-100?0.:t2;x[i]=y;}
            }else for(unsigned i=off;i<end;++i){
                const double v=std::isfinite(x[i])?x[i]:0.;
                const double y=d.b0*v+z1,t1=d.b1*v-d.a1*y+z2,t2=d.b2*v-d.a2*y;
                if(!std::isfinite(y)||!std::isfinite(t1)||!std::isfinite(t2)){z1=z2=0.;x[i]=0.;continue;}
                z1=std::abs(t1)<1e-100?0.:t1;z2=std::abs(t2)<1e-100?0.:t2;x[i]=y;
            }
            off=end;
        }
        s1=z1;s2=z2;
    }
#if SMT_EQ_PACKED_SSE2
    void processStereo(BlockCutSection& right,EqVectorFrame* x,unsigned n) noexcept {
        // Both lanes share coefficients (same band), but own recursive state.
        const auto b0=_mm_set1_pd(c.b0),b1=_mm_set1_pd(c.b1),b2=_mm_set1_pd(c.b2),a1=_mm_set1_pd(c.a1),a2=_mm_set1_pd(c.a2);
        const auto sign=_mm_set1_pd(-0.),max=_mm_set1_pd(std::numeric_limits<double>::max()),floor=_mm_set1_pd(1e-100);
        auto z1=_mm_set_pd(right.s1,s1),z2=_mm_set_pd(right.s2,s2);
        const auto finite=[&](__m128d v){return _mm_cmple_pd(_mm_andnot_pd(sign,v),max);};
        for(unsigned i=0;i<n;++i){
            const auto v=x[i].v;
            const auto y=_mm_add_pd(_mm_mul_pd(b0,v),z1);
            const auto t1=_mm_add_pd(_mm_sub_pd(_mm_mul_pd(b1,v),_mm_mul_pd(a1,y)),z2);
            const auto t2=_mm_sub_pd(_mm_mul_pd(b2,v),_mm_mul_pd(a2,y));
            const auto ok=_mm_and_pd(finite(y),_mm_and_pd(finite(t1),finite(t2)));
            z1=_mm_and_pd(t1,_mm_and_pd(ok,_mm_cmpge_pd(_mm_andnot_pd(sign,t1),floor)));
            z2=_mm_and_pd(t2,_mm_and_pd(ok,_mm_cmpge_pd(_mm_andnot_pd(sign,t2),floor)));
            x[i].v=_mm_and_pd(y,ok);
        }
        alignas(16) double a[2],b[2];_mm_store_pd(a,z1);_mm_store_pd(b,z2);s1=a[0];right.s1=a[1];s2=b[0];right.s2=b[1];
    }
#endif
    double process(double x) noexcept {processBlock(&x,1);return x;}
};
class BlockResonantCutSection {
    struct Bank {
        std::array<BlockCutSection,FractionalCutBranch::capacity> sections{};unsigned count=0;
        void set(const FractionalCutBranch& d) noexcept {count=d.count;for(unsigned i=0;i<count;++i)sections[i].set(d.sections[i]);}
        void reset() noexcept {for(unsigned i=0;i<count;++i)sections[i].reset();}
        bool matches(const Bank& r) const noexcept {if(count!=r.count)return false;for(unsigned i=0;i<count;++i)if(!sections[i].matches(r.sections[i]))return false;return true;}
        void processBlock(double* x,unsigned n) noexcept {for(unsigned i=0;i<count;++i)sections[i].processBlock(x,n);}
#if SMT_EQ_PACKED_SSE2
        void processStereo(Bank& r,EqVectorFrame* x,unsigned n) noexcept {for(unsigned i=0;i<count;++i)sections[i].processStereo(r.sections[i],x,n);}
#endif
    };
    Bank lo{},hi{};BlockCutSection resonance{};double blend=0.;bool active=false,exceptional=false;
public:
    bool set(const ResonantCutDesign& in) noexcept {
        ResonantCutDesign d;if(!compactDesign(in,d))return false;
        if(d.cut.lower.count==0||d.cut.lower.count>d.cut.lower.capacity||d.cut.upper.count>d.cut.upper.capacity||(d.cut.blend!=0.&&d.cut.upper.count==0)||(d.active&&!stable(d.resonance)))return false;
        for(const auto* b:{&d.cut.lower,&d.cut.upper})for(unsigned i=0;i<b->count;++i)if(!stable(b->sections[i]))return false;
        lo.set(d.cut.lower);hi.set(d.cut.upper);blend=d.cut.blend;active=d.active;if(active)resonance.set(d.resonance);reset();return true;
    }
    void reset() noexcept {lo.reset();hi.reset();resonance.reset();exceptional=false;}
    double process(double x) noexcept {
        if(!(std::abs(x)<=1e100))exceptional=true;
        if(!std::isfinite(x))x=0.;
        double a=x;lo.processBlock(&a,1);
        if(blend!=0.){double b=x;hi.processBlock(&b,1);a=(1.-blend)*a+blend*b;if(!std::isfinite(a)){lo.reset();hi.reset();a=0.;}}
        return active?resonance.process(a):a;
    }
    void processStereoBlock(BlockResonantCutSection& right,double* l,double* r,unsigned n) noexcept {
#if SMT_EQ_PACKED_SSE2
        if(blend!=right.blend||active!=right.active||!lo.matches(right.lo)||!hi.matches(right.hi)||(active&&!resonance.matches(right.resonance))){processBlock(l,n);right.processBlock(r,n);return;}
        for(unsigned off=0;off<n;){const unsigned k=std::min(eqBlockCapacity,n-off);auto* lp=l+off;auto* rp=r+off;
            bool safe=!exceptional&&!right.exceptional;for(unsigned i=0;i<k;++i)safe=safe&&(std::abs(lp[i])<=1e100)&&(std::abs(rp[i])<=1e100);
            if(!safe){for(unsigned i=0;i<k;++i){lp[i]=process(lp[i]);rp[i]=right.process(rp[i]);}off+=k;continue;}
            std::array<EqVectorFrame,eqBlockCapacity> a,b;
            for(unsigned i=0;i<k;++i)a[i].v=_mm_set_pd(rp[i],lp[i]);
            if(blend!=0.)std::copy_n(a.data(),k,b.data());
            lo.processStereo(right.lo,a.data(),k);
            if(blend!=0.){hi.processStereo(right.hi,b.data(),k);const auto w=_mm_set1_pd(blend),iw=_mm_set1_pd(1.-blend);
                bool overflow=false;const auto sign=_mm_set1_pd(-0.),max=_mm_set1_pd(std::numeric_limits<double>::max());
                for(unsigned i=0;i<k;++i){const auto v=_mm_add_pd(_mm_mul_pd(iw,a[i].v),_mm_mul_pd(w,b[i].v));const auto ok=_mm_cmple_pd(_mm_andnot_pd(sign,v),max);overflow=overflow||_mm_movemask_pd(ok)!=3;a[i].v=_mm_and_pd(v,ok);}
                if(overflow){lo.reset();hi.reset();right.lo.reset();right.hi.reset();exceptional=right.exceptional=true;}}
            if(active)resonance.processStereo(right.resonance,a.data(),k);
            for(unsigned i=0;i<k;++i){_mm_store_sd(lp+i,a[i].v);_mm_storeh_pd(rp+i,a[i].v);}
            off+=k;
        }
#else
        processBlock(l,n);right.processBlock(r,n);
#endif
    }
    void processBlock(double* x,unsigned n) noexcept {
        // Bounded scratch. Exceptional huge inputs use the exact sample recovery path.
        for(unsigned offset=0;offset<n;){const unsigned k=std::min(eqBlockCapacity,n-offset);auto* p=x+offset;
            bool safe=!exceptional;for(unsigned i=0;i<k;++i)if(!(std::abs(p[i])<=1e100)){safe=false;break;}
            if(!safe){for(unsigned i=0;i<k;++i)p[i]=process(p[i]);offset+=k;continue;}
            if(blend==0.)lo.processBlock(p,k);
            else {std::array<double,eqBlockCapacity> b;std::copy_n(p,k,b.data());lo.processBlock(p,k);hi.processBlock(b.data(),k);
                bool overflow=false;for(unsigned i=0;i<k;++i){p[i]=(1.-blend)*p[i]+blend*b[i];if(!std::isfinite(p[i])){p[i]=0.;overflow=true;}}
                if(overflow){lo.reset();hi.reset();exceptional=true;}
            }
            if(active)resonance.processBlock(p,k);
            offset+=k;
        }
    }
};
}
