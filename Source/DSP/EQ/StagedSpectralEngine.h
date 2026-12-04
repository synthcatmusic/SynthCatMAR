#pragma once
#include "SpectralTimingMailbox.h"

namespace synthcat::eq {
// Experimental single-owner scheduler. A frame is frozen at each hop boundary,
// then completed over the following hop. Exactly one extra hop of latency.
// Fixed configuration; no allocations/locks in process/reset. No packed FFT:
// separate channels preserve the reference arithmetic and isolation.
class StagedSpectralEngine {
    using C=std::complex<double>;
    static constexpr unsigned jobs=40;
    unsigned n=0,h=0,width=0,pos=0,elapsed=0,job=jobs,start=0;
    double rate=0.;std::uint64_t frames=0;
    unsigned displayLane=24; // audio owner only
    std::array<unsigned,3> validRun{};
    std::array<bool,3> used{},available{};
    std::vector<unsigned> reverse;
    std::vector<C> roots;
    std::vector<double> analysis,synthesis;
    std::array<std::array<std::vector<double>,2>,3> ring;
    std::array<std::array<std::vector<C>,2>,3> work;
    std::array<std::vector<double>,2> output;
    OptimizedSpectralMultiDynamics dynamics;
    std::unique_ptr<SpectralTimingMailbox> timing;
    struct Completed {
        std::array<double,24> peaks{};
        std::array<KeySource,24> sources{};
        std::array<std::vector<double>,2> cuts;
        unsigned nodeLane=24;
        std::vector<float> nodeCuts; // max across programme channels, one selected lane
        double peak(unsigned i) const noexcept {return i<24?peaks[i]:0.;}
        KeySource effectiveSource(unsigned i) const noexcept {return i<24?sources[i]:KeySource::internal;}
        double attenuation(unsigned c,unsigned k) const noexcept {return c<2&&k<cuts[c].size()?cuts[c][k]:0.;}
    } completed;
    static double clean(double x,double limit=1e100) noexcept {return std::isfinite(x)&&std::abs(x)<=limit?x:0.;}
    void fft(std::vector<C>& x,bool inverse) const noexcept {
        // Forward input already bit-reversed when the frame was frozen.
        if(inverse)for(unsigned i=0;i<n;++i)if(i<reverse[i])std::swap(x[i],x[reverse[i]]);
        for(unsigned len=2;len<=n;len*=2){const auto stride=n/len;
            for(unsigned i=0;i<n;i+=len)for(unsigned j=0;j<len/2;++j){const auto w=inverse?std::conj(roots[j*stride]):roots[j*stride];const auto a=x[i+j],b=w*x[i+j+len/2];x[i+j]=a+b;x[i+j+len/2]=a-b;}}
        if(inverse)for(auto& xj:x)xj/=double(n);
    }
    void capture() noexcept {
        if(timing)timing->consume(dynamics);
        start=(pos+h)&(2*n-1);job=0;
        for(unsigned s=0;s<3;++s){available[s]=used[s]&&(s==0||validRun[s]==n);if(!available[s])continue;
            for(unsigned c=0;c<(s==0?width:2);++c)for(unsigned i=0;i<n;++i)work[s][c][reverse[i]]=ring[s][c][(pos+i)&(n-1)]*analysis[i];}
    }
    SpectralFrame meta(unsigned s) noexcept {
        if(!available[s])return {};
        const unsigned w=s==0?width:2;
        return {{work[s][0].data(),w==2?work[s][1].data():nullptr},n/2+1,w,n,h,rate,frames};
    }
    void execute(unsigned j) noexcept {
        if(j<6){const unsigned s=j/2,c=j%2;if(available[s]&&(s!=0||c<width))fft(work[s][c],false);}
        else if(j==6)dynamics.beginFrame(meta(0),meta(1),meta(2));
        else if(j<10)dynamics.calibrateSource(j-7);
        else if(j<34)dynamics.processBand(j-10);
        else if(j==34)dynamics.finishFrame();
        else if(j<37){const unsigned c=j-35;if(c>=width)return;auto& w=work[0][c];
            for(unsigned k=0;k<=n/2;++k)w[k]={clean(w[k].real(),1e105),clean(w[k].imag(),1e105)};
            w[0]=w[0].real();w[n/2]=w[n/2].real();for(unsigned k=1;k<n/2;++k)w[n-k]=std::conj(w[k]);fft(w,true);}
        else if(j<39){const unsigned c=j-37;if(c>=width)return;for(unsigned i=0;i<n;++i)output[c][(start+i)&(2*n-1)]+=work[0][c][i].real()*synthesis[i];}
        else {for(unsigned i=0;i<24;++i){completed.peaks[i]=dynamics.peak(i);completed.sources[i]=dynamics.effectiveSource(i);}for(unsigned c=0;c<width;++c)for(unsigned k=0;k<=n/2;++k)completed.cuts[c][k]=dynamics.attenuation(c,k);
            // Capture at frame completion: live band state is partially updated
            // during staged jobs 10..33 and must never be published directly.
            completed.nodeLane=displayLane;
            if(displayLane<24)for(unsigned k=0;k<=n/2;++k){double cut=dynamics.bandAttenuation(displayLane,0,k);if(width==2)cut=std::max(cut,dynamics.bandAttenuation(displayLane,1,k));completed.nodeCuts[k]=static_cast<float>(cut);}
            ++frames;}
    }
    void pushKey(unsigned s,KeySample k) noexcept {
        if(!used[s])return;
        const bool valid=k.channels==1||k.channels==2;
        validRun[s]=valid?std::min(n,validRun[s]+1):0;
        ring[s][0][pos&(n-1)]=valid?clean(k.left):0.;ring[s][1][pos&(n-1)]=valid?clean(k.channels==2?k.right:k.left):0.;
    }
    StagedSpectralEngine& operator=(StagedSpectralEngine&&)=default;
public:
    StagedSpectralEngine()=default;
    StagedSpectralEngine(const StagedSpectralEngine&)=delete;
    StagedSpectralEngine& operator=(const StagedSpectralEngine&)=delete;
    bool prepare(double fs,unsigned fftSize,unsigned overlap,unsigned channels,const SpectralBandConfiguration& cfg){
        StagedSpectralEngine next;if(!next.dynamics.prepare(fs,fftSize,overlap,channels,cfg))return false;
        next.timing=std::make_unique<SpectralTimingMailbox>(fs,fftSize/overlap,cfg,next.dynamics.timingLeaders(),fftSize);
        next.n=fftSize;next.h=fftSize/overlap;next.rate=fs;next.width=channels;next.used={true,next.dynamics.uses(KeySource::pre),next.dynamics.uses(KeySource::external)};
        constexpr double pi=3.1415926535897932384626433832795;
        next.reverse.resize(fftSize);next.roots.resize(fftSize/2);next.analysis.resize(fftSize);next.synthesis.resize(fftSize);
        for(unsigned i=1;i<fftSize;++i)next.reverse[i]=(next.reverse[i>>1]>>1)|((i&1)?fftSize/2:0);
        for(unsigned k=0;k<fftSize/2;++k)next.roots[k]=std::polar(1.,-2.*pi*k/fftSize);
        for(unsigned i=0;i<fftSize;++i)next.analysis[i]=std::sin(pi*i/fftSize);
        for(unsigned j=0;j<next.h;++j){double sum=0.;for(unsigned i=j;i<fftSize;i+=next.h)sum+=next.analysis[i]*next.analysis[i];for(unsigned i=j;i<fftSize;i+=next.h)next.synthesis[i]=next.analysis[i]/sum;}
        for(unsigned s=0;s<3;++s)if(next.used[s])for(unsigned c=0;c<(s==0?channels:2);++c){next.ring[s][c].resize(fftSize);next.work[s][c].resize(fftSize);}
        for(unsigned c=0;c<channels;++c){next.output[c].resize(2*fftSize);next.completed.cuts[c].resize(fftSize/2+1);}
        next.completed.nodeCuts.resize(fftSize/2+1);
        *this=std::move(next);return true;
    }
    // Control producer only; never reads audio-owned mutable state.
    bool submitTiming(const SpectralBandConfiguration& cfg,bool allowEnvelope=false) noexcept {return timing&&timing->submit(cfg,allowEnvelope);}
    std::uint64_t timingRevision() const noexcept {return timing?timing->revision():0;}
    bool usesAuxiliaryKeys() const noexcept {return used[1]||used[2];}
    unsigned latency() const noexcept {return n+h;}
    unsigned fftSize() const noexcept {return n;}
    unsigned channels() const noexcept {return width;}
    std::uint64_t frameCount() const noexcept {return frames;}
    const Completed& telemetry() const noexcept {return completed;}
    void selectDisplayLane(unsigned lane) noexcept {displayLane=lane<24?lane:24;}
    void reset() noexcept {pos=elapsed=start=0;job=jobs;frames=0;validRun={};available={};dynamics.reset();completed.peaks={};completed.sources={};completed.nodeLane=24;
        for(auto& s:ring)for(auto& c:s)std::fill(c.begin(),c.end(),0.);
        for(auto& c:output)std::fill(c.begin(),c.end(),0.);
        for(auto& c:completed.cuts)std::fill(c.begin(),c.end(),0.);
    }
    bool process(double* l,double* r,std::size_t count,const KeyPair* keys=nullptr) noexcept {
        if(!count)return true;
        if(!width||!l||(width==2&&(!r||l==r)))return false;
        for(std::size_t i=0;i<count;++i){const auto k=keys?keys[i]:KeyPair{};pushKey(1,k.pre);pushKey(2,k.external);
            ring[0][0][pos&(n-1)]=clean(l[i]);l[i]=output[0][pos];output[0][pos]=0.;
            if(width==2){ring[0][1][pos&(n-1)]=clean(r[i]);r[i]=output[1][pos];output[1][pos]=0.;}
            pos=(pos+1)&(2*n-1);++elapsed;
            while(job<jobs&&(job+1)*h<=elapsed*jobs){execute(job);++job;}
            if(elapsed==h){elapsed=0;capture();}
        }return true;
    }
    bool processHistory(double* l,double* r,unsigned count,const dsp::SidechainHistory& history,int prefixLatency,int offset=0) noexcept {
        using H=dsp::SidechainHistory;
        if(!width||!l||(width==2&&(!r||l==r))||prefixLatency<0||prefixLatency>H::maxDelay||offset<0||offset>H::maxChunk||count>static_cast<unsigned>(H::maxChunk-offset))return false;
        std::array<KeyPair,128> keys{};
        for(unsigned i=0;i<count;){const unsigned len=std::min<unsigned>(count-i,keys.size());for(unsigned j=0;j<len;++j){auto p=history.read(H::Source::pre,prefixLatency,offset+static_cast<int>(i+j));auto e=history.read(H::Source::external,prefixLatency,offset+static_cast<int>(i+j));keys[j]={{p.left,p.right,p.channels},{e.left,e.right,e.channels}};}
            if(!process(l+i,width==2?r+i:nullptr,len,keys.data()))return false;
            i+=len;
        }return true;
    }
};
}
