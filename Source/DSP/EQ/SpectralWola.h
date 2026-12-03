#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>
#include <vector>

namespace synthcat::eq {
// 8.8a: causal, fixed-delay STFT/WOLA research core. One audio owner.
// prepare allocates; reset/process do not. No concurrent configuration.
struct SpectralFrame {
    std::array<std::complex<double>*,2> channels{};
    unsigned bins=0, width=0, fftSize=0, hop=0;
    double rate=0.;
    std::uint64_t index=0;
};
struct SpectralIdentity { void operator()(SpectralFrame) const noexcept {} };
class SpectralWola {
    using Complex=std::complex<double>;
    static constexpr double pi=3.1415926535897932384626433832795;
    static constexpr double inputLimit=1e100, binLimit=1e105;
    unsigned n=0,h=0,width=0,pos=0,hopPos=0;
    double rate=0.;std::uint64_t frames=0;
    std::vector<unsigned> reverse;
    std::vector<Complex> roots;
    std::vector<double> analysis,synthesis;
    std::array<std::vector<double>,2> input,output;
    std::array<std::vector<Complex>,2> work;
    static double clean(double x,double limit) noexcept {
        return std::isfinite(x)&&std::abs(x)<=limit?x:0.;
    }
    void fft(std::vector<Complex>& x,bool inverse) const noexcept {
        for(unsigned i=0;i<n;++i)if(i<reverse[i])std::swap(x[i],x[reverse[i]]);
        for(unsigned len=2;len<=n;len*=2){const auto stride=n/len;
            for(unsigned i=0;i<n;i+=len)for(unsigned j=0;j<len/2;++j){
                const auto w=inverse?std::conj(roots[j*stride]):roots[j*stride];
                const auto a=x[i+j],b=w*x[i+j+len/2];x[i+j]=a+b;x[i+j+len/2]=a-b;
            }
        }
        if(inverse)for(auto& xj:x)xj/=double(n);
    }
    template<class Processor> void finish(Processor& fn) noexcept {
        SpectralFrame f;f.bins=n/2+1;f.width=width;f.fftSize=n;f.hop=h;f.rate=rate;f.index=frames++;
        for(unsigned c=0;c<width;++c){auto& w=work[c];
            for(unsigned i=0;i<n;++i)w[i]=input[c][(pos+i)&(n-1)]*analysis[i];
            fft(w,false);f.channels[c]=w.data();
        }
        // Contract: callback modifies only [0,bins) of each present channel;
        // no allocation, locks, exceptions or retained pointers on audio thread.
        fn(f);
        for(unsigned c=0;c<width;++c){auto& w=work[c];
            for(unsigned k=0;k<=n/2;++k)w[k]={clean(w[k].real(),binLimit),clean(w[k].imag(),binLimit)};
            w[0]=w[0].real();w[n/2]=w[n/2].real();
            for(unsigned k=1;k<n/2;++k)w[n-k]=std::conj(w[k]);
            fft(w,true);
            for(unsigned i=0;i<n;++i){auto& y=output[c][(pos+i)&(n-1)];y+=w[i].real()*synthesis[i];}
        }
    }
public:
    bool prepare(double fs,unsigned fftSize,unsigned overlap,unsigned channels){
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||
            !(fftSize==1024||fftSize==2048||fftSize==4096||fftSize==8192)||
            !(overlap==2||overlap==4||overlap==8)||!(channels==1||channels==2))return false;
        SpectralWola next;next.n=fftSize;next.h=fftSize/overlap;next.width=channels;next.rate=fs;
        next.reverse.resize(fftSize);next.roots.resize(fftSize/2);
        next.analysis.resize(fftSize);next.synthesis.resize(fftSize);
        for(unsigned i=1;i<fftSize;++i)next.reverse[i]=(next.reverse[i>>1]>>1)|((i&1)?fftSize/2:0);
        for(unsigned k=0;k<fftSize/2;++k)next.roots[k]=std::polar(1.,-2.*pi*k/fftSize);
        for(unsigned i=0;i<fftSize;++i)next.analysis[i]=std::sin(pi*i/fftSize); // sqrt periodic Hann
        // Normalize the product of the analysis/synthesis windows by hop phase.
        for(unsigned j=0;j<next.h;++j){double sum=0.;
            for(unsigned i=j;i<fftSize;i+=next.h)sum+=next.analysis[i]*next.analysis[i];
            for(unsigned i=j;i<fftSize;i+=next.h)next.synthesis[i]=next.analysis[i]/sum;
        }
        for(unsigned c=0;c<channels;++c){next.input[c].resize(fftSize);next.output[c].resize(fftSize);next.work[c].resize(fftSize);}
        *this=std::move(next);return true;
    }
    void reset() noexcept {pos=hopPos=0;frames=0;
        for(unsigned c=0;c<width;++c){std::fill(input[c].begin(),input[c].end(),0.);std::fill(output[c].begin(),output[c].end(),0.);std::fill(work[c].begin(),work[c].end(),Complex{});}
    }
    unsigned latency() const noexcept {return n;} // includes causal frame scheduling
    unsigned fftSize() const noexcept {return n;}
    unsigned hopSize() const noexcept {return h;}
    std::uint64_t frameCount() const noexcept {return frames;}
    template<class Processor> bool process(double* l,double* r,std::size_t count,Processor&& fn) noexcept {
        static_assert(std::is_nothrow_invocable_v<Processor&,SpectralFrame>,"spectral processor must be noexcept");
        if(!count)return true;
        if(!n||!l||(width==2&&(!r||l==r)))return false;
        // Buffers must not partially overlap. Mono ignores the second pointer.
        for(std::size_t i=0;i<count;++i){
            input[0][pos]=clean(l[i],inputLimit);l[i]=output[0][pos];output[0][pos]=0.;
            if(width==2){input[1][pos]=clean(r[i],inputLimit);r[i]=output[1][pos];output[1][pos]=0.;}
            pos=(pos+1)&(n-1);
            if(++hopPos==h){hopPos=0;finish(fn);}
        }
        return true;
    }
    bool process(double* l,double* r,std::size_t count) noexcept {return process(l,r,count,SpectralIdentity{});}
};
}
