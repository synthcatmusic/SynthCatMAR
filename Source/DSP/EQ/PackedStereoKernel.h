#pragma once
#include "VariableShape.h"
#include <limits>
#if !defined(SMT_EQ_FORCE_SCALAR) && (defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP>=2))
#define SMT_EQ_PACKED_SSE2 1
#include <emmintrin.h>
#else
#define SMT_EQ_PACKED_SSE2 0
#endif
namespace synthcat::eq {
#if SMT_EQ_PACKED_SSE2
// Two independent channels in SSE2 lanes. No fast-math, FTZ or DAZ changes.
// Same DF2T recurrence, finite recovery and 1e-100 state floor as Section.
class PackedStereoKernel {
    using V=__m128d;
    static V finite(V x) noexcept {return _mm_cmple_pd(_mm_andnot_pd(_mm_set1_pd(-0.),x),_mm_set1_pd(std::numeric_limits<double>::max()));}
    static V clean(V x) noexcept {return _mm_and_pd(x,finite(x));}
    static V floorState(V x) noexcept {return _mm_and_pd(x,_mm_cmpge_pd(_mm_andnot_pd(_mm_set1_pd(-0.),x),_mm_set1_pd(1e-100)));}
    struct Pair {
        Coeff c{}; V s1=_mm_setzero_pd(),s2=_mm_setzero_pd();
        void set(Coeff d) noexcept {c=d;reset();}
        void reset() noexcept {s1=s2=_mm_setzero_pd();}
        void keep(V mask) noexcept {s1=_mm_and_pd(s1,mask);s2=_mm_and_pd(s2,mask);}
        V process(V x) noexcept {
            // Caller supplies finite samples. Output is always finite.
            const V y=_mm_add_pd(_mm_mul_pd(_mm_set1_pd(c.b0),x),s1);
            const V n1=_mm_add_pd(_mm_sub_pd(_mm_mul_pd(_mm_set1_pd(c.b1),x),_mm_mul_pd(_mm_set1_pd(c.a1),y)),s2);
            const V n2=_mm_sub_pd(_mm_mul_pd(_mm_set1_pd(c.b2),x),_mm_mul_pd(_mm_set1_pd(c.a2),y));
            const V ok=_mm_and_pd(finite(y),_mm_and_pd(finite(n1),finite(n2)));
            s1=_mm_and_pd(floorState(n1),ok);s2=_mm_and_pd(floorState(n2),ok);
            return _mm_and_pd(y,ok);
        }
    };
    struct Bank {
        std::array<Pair,FractionalCutBranch::capacity> sections{}; unsigned count=0;
        template<class D> void set(const D& d) noexcept {count=static_cast<unsigned>(d.count);for(unsigned i=0;i<count;++i)sections[i].set(d.sections[i]);}
        void reset() noexcept {for(unsigned i=0;i<count;++i)sections[i].reset();}
        void keep(V mask) noexcept {for(unsigned i=0;i<count;++i)sections[i].keep(mask);}
        V process(V x) noexcept {for(unsigned i=0;i<count;++i)x=sections[i].process(x);return x;}
    };
public:
    // These overloads consume already validated designs from the slot designer.
    void set(Coeff d) noexcept {CutDesign b;b.count=1;b.sections[0]=d;set(b);}
    void set(const CutDesign& d) noexcept {lo.set(d);hi.count=0;blend=0.;scale=1.;scaleActive=resonanceActive=false;}
    void set(const TiltDesign& d) noexcept {lo.set(d);hi.count=0;blend=0.;scale=d.scale;scaleActive=true;resonanceActive=false;}
    void set(const ResonantCutDesign& d) noexcept {lo.set(d.cut.lower);hi.set(d.cut.upper);blend=d.cut.blend;scale=1.;scaleActive=false;resonanceActive=d.active;if(d.active)resonance.set(d.resonance);}
    void reset() noexcept {lo.reset();hi.reset();resonance.reset();}
    void process(double& l,double& r) noexcept {
        const V x=clean(_mm_set_pd(r,l)); V y=lo.process(x);
        if(blend!=0.){
            y=_mm_add_pd(_mm_mul_pd(_mm_set1_pd(1.-blend),y),_mm_mul_pd(_mm_set1_pd(blend),hi.process(x)));
            const V ok=finite(y);if(_mm_movemask_pd(ok)!=3){lo.keep(ok);hi.keep(ok);y=_mm_and_pd(y,ok);}
        }
        if(scaleActive){y=_mm_mul_pd(y,_mm_set1_pd(scale));const V ok=finite(y);if(_mm_movemask_pd(ok)!=3){lo.keep(ok);y=_mm_and_pd(y,ok);}}
        if(resonanceActive)y=resonance.process(y);
        alignas(16) double out[2];_mm_store_pd(out,y);l=out[0];r=out[1];
    }
private: Bank lo{},hi{}; Pair resonance{};double blend=0.,scale=1.;bool scaleActive=false,resonanceActive=false;
};
#endif
}
