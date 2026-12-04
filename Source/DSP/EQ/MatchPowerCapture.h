#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace synthcat::eq::match {
// Single-owner, off-audio-thread accumulator. No shared state or display FFT.
// Independent instances may capture source and reference at different times.
template<std::size_t Points> class PowerCapture {
    static_assert(Points>0,"nonempty grid required");
public:
    using Curve=std::array<double,Points>;
    using Edges=std::array<double,Points+1>;
    enum class State { idle, capturing, complete, invalid };
    bool prepare(double rate,std::size_t size,const Edges& edges) {
        state=State::idle; n=0;
        if(!std::isfinite(rate)||rate<8000||rate>384000||size<1024||size>32768||(size&(size-1)))return false;
        for(std::size_t i=0;i<edges.size();++i)
            if(!std::isfinite(edges[i])||edges[i]<0||edges[i]>rate/2||(i&&edges[i]<=edges[i-1]))return false;
        left.resize(size);right.resize(size);window.resize(size);work.resize(size);roots.resize(size/2);reverse.resize(size);weights.clear();
        double sum=0;reverse[0]=0;
        for(std::size_t i=0;i<size;++i){
            if(i)reverse[i]=(reverse[i/2]>>1)|((i&1)?size/2:0);
            window[i]=.5-.5*std::cos(2*pi*double(i)/size);sum+=window[i]*window[i];
        }
        for(std::size_t i=0;i<size/2;++i)roots[i]=std::polar(1.,-2*pi*double(i)/size);
        const double df=rate/size;
        for(std::size_t k=0;k<=size/2;++k){
            const double lo=std::max(0.,(double(k)-.5)*df),hi=std::min(rate/2,(double(k)+.5)*df);
            for(std::size_t c=0;c<Points;++c){const double overlap=std::min(hi,edges[c+1])-std::max(lo,edges[c]);if(overlap>0)weights.push_back({k,c,overlap/(hi-lo)});}
        }
        n=size;fs=rate;scale=1./(size*sum);return true;
    }
    bool start() noexcept {
        if(!n)return false;
        total={};result={};filled=frames=0;havePosition=false;state=State::capturing;return true;
    }
    // Samples must be contiguous and from a single source. A gap or nonfinite
    // sample invalidates the entire take; a fresh start is required.
    bool push(std::uint64_t position,const float* l,const float* r,std::size_t count) noexcept {
        if(state!=State::capturing)return false;
        if(!count)return true;
        if(!l||count>std::numeric_limits<std::uint64_t>::max()-position||(havePosition&&position!=next))return fail();
        // Bound time and cumulative counters; reject rather than silently truncate.
        const auto cap=static_cast<std::uint64_t>(120*fs);
        const auto used=static_cast<std::uint64_t>(frames)*n+filled;
        if(count>cap-used)return fail();
        havePosition=true;next=position+count;
        for(std::size_t i=0;i<count;++i){
            const double a=l[i],b=r?r[i]:a;
            if(!std::isfinite(a)||!std::isfinite(b)||std::abs(a)>1e6||std::abs(b)>1e6)return fail();
            left[filled]=a;right[filled]=b;
            if(++filled==n){accumulate(left);accumulate(right);++frames;filled=0;}
        }
        return true;
    }
    // Require at least one second of complete windows. Discard incomplete tail.
    // No implicit zero padding, no overlap weighting, no mono phase cancellation.
    bool finish() noexcept {
        if(state!=State::capturing)return false;
        if(double(frames)*n<fs)return fail();
        for(std::size_t i=0;i<Points;++i)result[i]=total[i]/(2.*frames);
        state=State::complete;return true;
    }
    void cancel() noexcept {state=State::idle;total={};result={};filled=frames=0;havePosition=false;}
    State status() const noexcept {return state;}
    std::size_t frameCount() const noexcept {return frames;}
    double seconds() const noexcept {return n?double(frames)*n/fs:0.;}
    bool read(Curve& out) const noexcept {if(state!=State::complete)return false;out=result;return true;}
private:
    bool fail() noexcept {state=State::invalid;total={};result={};filled=frames=0;havePosition=false;return false;}
    void accumulate(const std::vector<double>& input) noexcept {
        for(std::size_t i=0;i<n;++i){const auto j=reverse[i];work[i]=input[j]*window[j];}
        for(std::size_t len=2;len<=n;len*=2)for(std::size_t i=0;i<n;i+=len)for(std::size_t j=0;j<len/2;++j){const auto a=work[i+j],b=work[i+j+len/2]*roots[j*(n/len)];work[i+j]=a+b;work[i+j+len/2]=a-b;}
        for(const auto& w:weights){const double oneSided=(w.bin==0||w.bin==n/2)?1.:2.;total[w.cell]+=std::norm(work[w.bin])*scale*oneSided*w.fraction;}
    }
    struct Weight{std::size_t bin,cell;double fraction;};
    static constexpr double pi=3.14159265358979323846;
    std::vector<double> left,right,window;
    std::vector<std::complex<double>> work,roots;
    std::vector<std::size_t> reverse;
    std::vector<Weight> weights;
    Curve total{},result{};
    std::size_t n=0,filled=0,frames=0;double fs=0,scale=0;
    std::uint64_t next=0;bool havePosition=false;State state=State::idle;
};
}
