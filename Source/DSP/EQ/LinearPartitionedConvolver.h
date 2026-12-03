#pragma once
#include "LinearPhaseDesign.h"
#include <array>
#include <utility>

namespace synthcat::eq {
// Uniform overlap-add, frequency-domain delay line, double precision.
// Prepare/destruction off audio thread; process/reset single audio owner.
// One fixed FIR shared by 1 or 2 independent lanes. Latency = FIR delay + P.
class LinearPartitionedConvolver {
    using Complex=std::complex<double>;
    struct Plan {
        std::vector<std::size_t> reverse;
        std::vector<Complex> roots;
        void prepare(std::size_t n){
            reverse.resize(n);roots.resize(n/2);
            for(std::size_t i=1;i<n;++i)reverse[i]=(reverse[i>>1]>>1)|((i&1)?n/2:0);
            for(std::size_t k=0;k<n/2;++k)roots[k]=std::polar(1.,-2.*linearPi*double(k)/double(n));
        }
        void transform(std::vector<Complex>& x,bool inverse) const noexcept {
            const auto n=x.size();
            for(std::size_t i=0;i<n;++i)if(i<reverse[i])std::swap(x[i],x[reverse[i]]);
            for(std::size_t len=2;len<=n;len*=2){
                const auto stride=n/len;
                for(std::size_t i=0;i<n;i+=len)for(std::size_t j=0;j<len/2;++j){
                    const auto w=inverse?std::conj(roots[j*stride]):roots[j*stride];
                    const auto a=x[i+j],b=w*x[i+j+len/2];x[i+j]=a+b;x[i+j+len/2]=a-b;
                }
            }
            if(inverse)for(auto& v:x)v/=double(n);
        }
    };
    struct Lane {
        std::vector<double> input,output,overlap;
        std::vector<Complex> history,work;
        std::size_t pos=0,head=0;
        void prepare(std::size_t p,std::size_t k){input.resize(p);output.resize(p);overlap.resize(p);history.resize(k*(p+1));work.resize(2*p);}
        void reset() noexcept {
            std::fill(input.begin(),input.end(),0.);std::fill(output.begin(),output.end(),0.);
            std::fill(overlap.begin(),overlap.end(),0.);std::fill(history.begin(),history.end(),Complex{});
            std::fill(work.begin(),work.end(),Complex{});pos=head=0;
        }
    };
    Plan plan;std::vector<Complex> kernel;std::array<Lane,2> lanes;
    unsigned p=0,k=0,d=0,channels=0;
    static constexpr double limit=1e100; // explicit out-of-domain protection; ample headroom for FFT products
    void finish(Lane& l) noexcept {
        for(unsigned i=0;i<p;++i){l.work[i]=l.input[i];l.work[i+p]=0.;}
        plan.transform(l.work,false);
        const auto bins=p+1u;
        auto* current=l.history.data()+l.head*bins;
        std::copy_n(l.work.begin(),bins,current);
        std::fill(l.work.begin(),l.work.end(),Complex{});
        auto h=l.head;
        for(unsigned j=0;j<k;++j){
            const auto* x=l.history.data()+h*bins;const auto* f=kernel.data()+std::size_t(j)*bins;
            for(unsigned b=0;b<bins;++b)l.work[b]+=x[b]*f[b];
            h=h?h-1:k-1;
        }
        l.work[0]=l.work[0].real();l.work[p]=l.work[p].real();
        for(unsigned b=1;b<p;++b)l.work[2*p-b]=std::conj(l.work[b]);
        plan.transform(l.work,true);
        for(unsigned i=0;i<p;++i){
            const double y=l.work[i].real()+l.overlap[i],tail=l.work[i+p].real();
            if(!std::isfinite(y)||!std::isfinite(tail)){l.reset();return;}
            l.output[i]=y;l.overlap[i]=tail;
        }
        l.head=(l.head+1)%k;
    }
    double tick(Lane& l,double x) noexcept {
        const double y=l.output[l.pos];l.input[l.pos]=std::isfinite(x)&&std::abs(x)<=limit?x:0.;
        if(++l.pos==p){l.pos=0;finish(l);}return y;
    }
public:
    bool prepare(const LinearFIR& f,unsigned partition=256,unsigned channelCount=2){
        if(!std::isfinite(f.rate)||f.rate<8000.||f.rate>384000.||!(f.delay==512||f.delay==2048||f.delay==8192)||
           f.taps.size()!=2u*f.delay+1u||!(partition==128||partition==256||partition==512)||channelCount<1||channelCount>2)return false;
        for(std::size_t i=0;i<f.taps.size();++i)if(!std::isfinite(f.taps[i])||std::abs(f.taps[i])>limit||f.taps[i]!=f.taps[f.taps.size()-1-i])return false;
        LinearPartitionedConvolver next;next.p=partition;next.d=f.delay;next.channels=channelCount;
        next.k=static_cast<unsigned>((f.taps.size()+partition-1)/partition);
        next.plan.prepare(2*partition);next.kernel.resize(std::size_t(next.k)*(partition+1));
        std::vector<Complex> tmp(2*partition);
        for(unsigned j=0;j<next.k;++j){
            std::fill(tmp.begin(),tmp.end(),Complex{});
            for(unsigned i=0;i<partition;++i){const auto index=std::size_t(j)*partition+i;if(index<f.taps.size())tmp[i]=f.taps[index];}
            next.plan.transform(tmp,false);std::copy_n(tmp.begin(),partition+1,next.kernel.begin()+std::size_t(j)*(partition+1));
        }
        for(unsigned c=0;c<channelCount;++c)next.lanes[c].prepare(partition,next.k);
        *this=std::move(next);return true;
    }
    unsigned latency() const noexcept {return p?d+p:0;}
    unsigned bufferingLatency() const noexcept {return p;}
    unsigned partitions() const noexcept {return k;}
    unsigned channelCount() const noexcept {return channels;}
    void reset() noexcept {for(auto& l:lanes)l.reset();}
    // Planar in-place audio. No allocations or pointer retention. Caller owns buffers.
    // Invalid layout rejects without processing or changing state.
    bool process(double* left,double* right,std::size_t frames) noexcept {
        if(!p||(!left&&frames)||(channels==2&&frames&&(!right||right==left))||(channels==1&&right))return false;
        for(std::size_t i=0;i<frames;++i)left[i]=tick(lanes[0],left[i]);
        if(channels==2)for(std::size_t i=0;i<frames;++i)right[i]=tick(lanes[1],right[i]);
        return true;
    }
};
}
