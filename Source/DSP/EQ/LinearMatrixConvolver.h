#pragma once
#include "LinearMatrixDesign.h"
#include "AdaptiveHybridSlotEngine.h"
namespace synthcat::eq {
// Two shared input spectral histories, two inverse FFTs, up to four paths.
// Single audio owner; prepare only while stopped. No live kernel exchange.
class LinearMatrixConvolver {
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
    Plan plan;
    std::array<std::vector<Complex>,4> kernels;
    std::array<std::vector<Complex>,2> history,work;
    std::array<std::vector<double>,2> input,output,overlap,dry;
    unsigned p=0,k=0,d=0,width=0,pos=0,head=0,dryPos=0;
    static constexpr double limit=1e100;
    void finish() noexcept {
        const unsigned bins=p+1;
        for(unsigned c=0;c<width;++c){auto& w=work[c];
            for(unsigned i=0;i<p;++i){w[i]=input[c][i];w[i+p]=0.;}
            plan.transform(w,false);std::copy_n(w.begin(),bins,history[c].begin()+std::size_t(head)*bins);
        }
        for(unsigned o=0;o<width;++o){auto& w=work[o];std::fill(w.begin(),w.end(),Complex{});
            for(unsigned i=0;i<width;++i){const auto& f=kernels[2*o+i];if(f.empty())continue;
                auto h=head;
                for(unsigned j=0;j<k;++j){const auto* x=history[i].data()+std::size_t(h)*bins;const auto* a=f.data()+std::size_t(j)*bins;
                    for(unsigned b=0;b<bins;++b)w[b]+=x[b]*a[b];
                    h=h?h-1:k-1;
                }
            }
            w[0]=w[0].real();w[p]=w[p].real();for(unsigned b=1;b<p;++b)w[2*p-b]=std::conj(w[b]);
            plan.transform(w,true);
            for(unsigned i=0;i<p;++i){const double y=w[i].real()+overlap[o][i],tail=w[i+p].real();
                if(!std::isfinite(y)||!std::isfinite(tail)){reset();return;}
                output[o][i]=y;overlap[o][i]=tail;
            }
        }
        head=(head+1)%k;
    }
public:
    bool prepare(const LinearMatrixFIR& f,unsigned partition=256){
        if(!std::isfinite(f.rate)||f.rate<8000.||f.rate>384000.||!(f.delay==512||f.delay==2048||f.delay==8192)||
           !(partition==128||partition==256||partition==512)||(f.channels!=1&&f.channels!=2))return false;
        for(unsigned o=0;o<2;++o)for(unsigned i=0;i<2;++i){const auto& h=f.taps[2*o+i];
            if(o>=f.channels||i>=f.channels){if(!h.empty())return false;continue;}
            if(h.size()!=2*f.delay+1)return false;
            for(std::size_t j=0;j<h.size();++j)if(!std::isfinite(h[j])||std::abs(h[j])>limit||h[j]!=h[h.size()-1-j])return false;
        }
        LinearMatrixConvolver next;next.p=partition;next.d=f.delay;next.width=f.channels;
        next.k=(2*f.delay+1+partition-1)/partition;next.plan.prepare(2*partition);
        const unsigned bins=partition+1;std::vector<Complex> tmp(2*partition);
        for(unsigned o=0;o<f.channels;++o)for(unsigned i=0;i<f.channels;++i){const auto& h=f.taps[2*o+i];auto& a=next.kernels[2*o+i];
            if(std::all_of(h.begin(),h.end(),[](double x){return x==0.;}))continue;
            a.resize(std::size_t(next.k)*bins);
            for(unsigned j=0;j<next.k;++j){std::fill(tmp.begin(),tmp.end(),Complex{});
                for(unsigned b=0;b<partition;++b){auto at=std::size_t(j)*partition+b;if(at<h.size())tmp[b]=h[at];}
                next.plan.transform(tmp,false);std::copy_n(tmp.begin(),bins,a.begin()+std::size_t(j)*bins);
            }
        }
        for(unsigned c=0;c<f.channels;++c){next.history[c].resize(std::size_t(next.k)*bins);next.work[c].resize(2*partition);
            next.input[c].resize(partition);next.output[c].resize(partition);next.overlap[c].resize(partition);next.dry[c].resize(next.latency());}
        *this=std::move(next);return true;
    }
    bool configure(double fs,unsigned channels,const SlotConfiguration& cfg,LinearResolution res,unsigned partition=256,LinearWindow window=LinearWindow::positive){
        LinearMatrixFIR f;return designLinearMatrix(fs,channels,cfg,res,f,window)&&prepare(f,partition);
    }
    // Dynamic Linear Phase is not implemented. Reject active dynamic slots,
    // rather than quietly losing dynamics or altering phase with IIR fallback.
    bool configure(double fs,unsigned channels,const AdaptiveHybridConfiguration& cfg,LinearResolution res,unsigned partition=256,LinearWindow window=LinearWindow::positive){
        for(unsigned i=0;i<slotCount;++i)if(cfg.audio.slots[i].enabled&&cfg.dynamics[i].enabled)return false;
        return configure(fs,channels,cfg.audio,res,partition,window);
    }
    unsigned latency() const noexcept{return p?d+p:0;}
    unsigned channelCount() const noexcept{return width;}
    unsigned activePaths() const noexcept{unsigned n=0;for(const auto& a:kernels)n+=!a.empty();return n;}
    void reset() noexcept {
        for(auto* a:{&history,&work})for(auto& v:*a)std::fill(v.begin(),v.end(),Complex{});
        for(auto* a:{&input,&output,&overlap,&dry})for(auto& v:*a)std::fill(v.begin(),v.end(),0.);
        pos=head=dryPos=0;
    }
    // Bypass keeps both wet and dry histories running and is delay-aligned.
    // Switching is abrupt (no crossfade); caller must smooth if required.
    bool process(double* l,double* r,std::size_t frames,bool bypass=false) noexcept {
        if(!p||(!l&&frames)||(width==2&&frames&&(!r||l==r))||(width==1&&r))return false;
        for(std::size_t n=0;n<frames;++n){double* ptr[2]={l,r};
            for(unsigned c=0;c<width;++c){double x=ptr[c][n];if(!std::isfinite(x)||std::abs(x)>limit)x=0.;
                const double delayed=dry[c][dryPos];dry[c][dryPos]=x;input[c][pos]=x;
                ptr[c][n]=bypass?delayed:output[c][pos];}
            if(++dryPos==latency())dryPos=0;
            if(++pos==p){pos=0;finish();}
        }
        return true;
    }
};
}
