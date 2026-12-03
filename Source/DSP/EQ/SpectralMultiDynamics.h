#pragma once
#include "SpectralDynamics.h"
#include "SpectralBandEnvelope.h"
#include "RoutedDynamicDetector.h"
#include "../Sidechain/SidechainHistory.h"

namespace synthcat::eq {
struct SpectralBandSettings {
    bool enabled=false;
    KeySource source=KeySource::internal;
    SpectralDynamicsSettings dynamics{};
    SpectralBandEnvelope envelope{};
};
using SpectralBandConfiguration=std::array<SpectralBandSettings,24>;
struct SpectralTimingFrame {
    std::array<double,24> attack{},release{},depth{};
    std::array<unsigned,24> detectorLeader{};
    bool regroup=false;
    std::uint64_t revision=0;
};

// Forward-only STFT for an already time-aligned auxiliary input. Every sample
// advances the clock. Missing input invalidates the frame until N valid samples
// have arrived; valid silence remains valid. Mono keys duplicate to stereo.
class SpectralKeyAnalysis {
    using C=std::complex<double>;
    unsigned n=0,pos=0,validRun=0;
    std::vector<unsigned> reverse;
    std::vector<C> roots;
    std::vector<double> window;
    std::array<std::vector<double>,2> ring;
    std::array<std::vector<C>,2> work;
    static double clean(double x) noexcept {return std::isfinite(x)&&std::abs(x)<=1e100?x:0.;}
public:
    bool prepare(unsigned fft){
        if(!(fft==1024||fft==2048||fft==4096||fft==8192))return false;
        n=fft;reverse.assign(n,0);roots.resize(n/2);window.resize(n);
        constexpr double pi=3.1415926535897932384626433832795;
        for(unsigned i=1;i<n;++i)reverse[i]=(reverse[i>>1]>>1)|((i&1)?n/2:0);
        for(unsigned i=0;i<n/2;++i)roots[i]=std::polar(1.,-2*pi*i/n);
        for(unsigned i=0;i<n;++i)window[i]=std::sin(pi*i/n);
        for(unsigned c=0;c<2;++c){ring[c].assign(n,0.);work[c].resize(n);}reset();return true;
    }
    void reset() noexcept {pos=validRun=0;for(auto& r:ring)std::fill(r.begin(),r.end(),0.);}
    void push(KeySample s) noexcept {
        if(!n)return;
        const bool valid=s.channels==1||s.channels==2;
        validRun=valid?std::min(n,validRun+1):0;
        ring[0][pos]=valid?clean(s.left):0.;ring[1][pos]=valid?clean(s.channels==2?s.right:s.left):0.;pos=(pos+1)&(n-1);
    }
    bool ready() const noexcept {return n&&validRun==n;}
    SpectralFrame analyse(SpectralFrame meta) noexcept {
        if(!ready()||meta.fftSize!=n||meta.bins!=n/2+1)return {};
        meta.width=2;
        for(unsigned c=0;c<2;++c){auto& x=work[c];
            for(unsigned i=0;i<n;++i)x[reverse[i]]=ring[c][(pos+i)&(n-1)]*window[i];
            for(unsigned len=2;len<=n;len*=2)for(unsigned i=0;i<n;i+=len)for(unsigned j=0;j<len/2;++j){const auto a=x[i+j],b=roots[j*(n/len)]*x[i+j+len/2];x[i+j]=a+b;x[i+j+len/2]=a-b;}
            meta.channels[c]=x.data();
        }return meta;
    }
};

// One programme WOLA, shared calibration/prefix sums per used source, one
// independent temporal state per band/bin/channel. Overlap = max attenuation,
// never additive dB; no gain boosts. Only the audio owner reads telemetry.
template<bool Optimized=false>
class SpectralMultiDynamicsT {
    using C=std::complex<double>;
    struct Geometry { unsigned a,d,e,z,count; };
    struct Band {
        SpectralBandSettings cfg{};unsigned lo=0,end=0;
        double attack=0.,release=0.,peak=0.;KeySource effective=KeySource::internal;
        std::array<std::vector<double>,2> goal,state;
        unsigned leader=24,detectorLeader=24; double slope=0.;
        bool sharesDetector=false;
        std::array<std::vector<double>,2> smoothed; // shared pre-envelope goal
        std::vector<Geometry> geometry;
        std::vector<double> envelope; // immutable prepare-time depth per bin
        const double* liveEnvelope=nullptr; // audio-owned mailbox slot until next adoption
    };
    struct Levels {std::array<std::vector<double>,2> db,prefix;};
    unsigned n=0,h=0,width=0,bins=0;double fs=0.,scale=0.;
    std::array<Band,24> bands;
    std::array<bool,3> used{};
    std::array<Levels,3> levels;
    std::array<SpectralFrame,3> frameSources{};
    std::array<bool,3> frameAvailable{};bool frameActive=false;
    std::array<std::vector<double>,2> combined;
    static double safe(double x) noexcept {return std::isfinite(x)&&std::abs(x)<=1e105?x:0.;}
    static double magnitude(C x) noexcept {return std::hypot(safe(x.real()),safe(x.imag()));}
    bool valid(SpectralFrame f,bool key=false) const noexcept {
        return n&&f.fftSize==n&&f.hop==h&&f.bins==bins&&f.rate==fs&&
            (key?(f.width==1||f.width==2):f.width==width)&&f.channels[0]&&
            (f.width==1||(f.channels[1]&&f.channels[1]!=f.channels[0]));
    }
    static bool equivalent(const Band& a,const Band& b) noexcept {
        const auto& x=a.cfg.dynamics;const auto& y=b.cfg.dynamics;
        return a.lo==b.lo&&a.end==b.end&&a.cfg.source==b.cfg.source&&a.cfg.envelope==b.cfg.envelope&&
            x.prominenceDb==y.prominenceDb&&x.ratio==y.ratio&&x.maxCutDb==y.maxCutDb&&
            x.gateDb==y.gateDb&&x.attackMs==y.attackMs&&x.releaseMs==y.releaseMs&&
            x.link==y.link&&x.radius==y.radius&&x.guard==y.guard&&x.smooth==y.smooth;
    }
    static bool equivalentDetector(const Band& a,const Band& b,bool compareDepth=true) noexcept {
        const auto& x=a.cfg.dynamics;const auto& y=b.cfg.dynamics;
        // Only parametric masks share pre-envelope goals. Legacy regions retain
        // their exact original arithmetic and scheduling path.
        return a.cfg.envelope.shape!=SpectralEnvelopeShape::region&&b.cfg.envelope.shape!=SpectralEnvelopeShape::region&&
            a.lo==b.lo&&a.end==b.end&&a.cfg.source==b.cfg.source&&
            x.prominenceDb==y.prominenceDb&&x.ratio==y.ratio&&(!compareDepth||x.maxCutDb==y.maxCutDb)&&
            x.gateDb==y.gateDb&&x.link==y.link&&x.radius==y.radius&&x.guard==y.guard&&x.smooth==y.smooth;
    }
    void applyGoal(Band& b,unsigned c,unsigned k,double goal) noexcept {
        if(!b.envelope.empty())goal*=b.liveEnvelope?b.liveEnvelope[k]:b.envelope[k];
        auto& a=b.state[c][k];a+=(goal-a)*(goal>a?b.attack:b.release);
        if(a<1e-12)a=0.;
        b.peak=std::max(b.peak,a);auto& out=combined[c][b.lo+k];out=std::max(out,a);
    }
    const Band& representative(unsigned i) const noexcept {
        const auto& b=bands[i];return b.leader<24?bands[b.leader]:b;
    }
    // Fixed radius for the interior, retaining exact summation order. Boundary
    // bins use the truncated triangular kernel and its original normalization.
    template<unsigned R,bool Cache=false> void smoothUpdate(Band& b,unsigned c) noexcept {
        const unsigned size=b.end-b.lo;const auto& t=b.goal[c];const double cap=b.cfg.dynamics.maxCutDb;
        for(unsigned k=0;k<size;++k){double total=0.,weight=0.;
            if(k>=R&&size-k>R){
                for(unsigned j=0;j<2*R+1;++j){const double w=R+1.-std::abs(double(j)-R);total+=w*t[k-R+j];}
                weight=(R+1.)*(R+1.);
            }else{
                const unsigned lo=k>R?k-R:0,hi=std::min(size-1,k+R);
                for(unsigned j=lo;j<=hi;++j){double w=R+1.-std::abs(double(j)-k);total+=w*t[j];weight+=w;}
            }
            const double goal=std::clamp(total/weight,0.,cap);
            if constexpr(Cache)b.smoothed[c][k]=goal;
            applyGoal(b,c,k,goal);
        }
    }
    template<bool Cache=false> void smoothDispatch(Band& b,unsigned c) noexcept {
        switch(b.cfg.dynamics.smooth){
        case 0: smoothUpdate<0,Cache>(b,c);break;
        case 1: smoothUpdate<1,Cache>(b,c);break;
        case 2: smoothUpdate<2,Cache>(b,c);break;
        case 3: smoothUpdate<3,Cache>(b,c);break;
        case 4: smoothUpdate<4,Cache>(b,c);break;
        case 5: smoothUpdate<5,Cache>(b,c);break;
        case 6: smoothUpdate<6,Cache>(b,c);break;
        case 7: smoothUpdate<7,Cache>(b,c);break;
        case 8: smoothUpdate<8,Cache>(b,c);break;
        default: break; // rejected by prepare
        }
    }
    void calibrate(unsigned source,SpectralFrame f) noexcept {
        auto& dst=levels[source];
        for(unsigned c=0;c<width;++c){auto& l=dst.db[c];auto& p=dst.prefix[c];p[0]=0.;
            for(unsigned k=0;k<bins;++k){double m=magnitude(f.channels[f.width==1?0:c][k]);
                if(width==1&&f.width==2)m=std::max(m,magnitude(f.channels[1][k]));
                l[k]=20.*std::log10(std::max(1e-12,m*scale*(k==0||k+1==bins?.5:1.)));p[k+1]=p[k]+l[k];}
        }
    }
public:
    bool prepare(double rate,unsigned fft,unsigned overlap,unsigned channels,const SpectralBandConfiguration& cfg){
        if(!std::isfinite(rate)||rate<8000.||rate>384000.||!(fft==1024||fft==2048||fft==4096||fft==8192)||!(overlap==2||overlap==4||overlap==8)||!(channels==1||channels==2))return false;
        SpectralMultiDynamicsT next;next.n=fft;next.h=fft/overlap;next.width=channels;next.bins=fft/2+1;next.fs=rate;
        double sum=0.;for(unsigned i=0;i<fft;++i)sum+=std::sin(3.1415926535897932384626433832795*i/fft);next.scale=2./sum;
        for(unsigned i=0;i<24;++i){auto& b=next.bands[i];b.cfg=cfg[i];if(!b.cfg.enabled)continue;
            const auto& s=b.cfg.dynamics;SpectralDynamics validator;
            if(!validKeySource(b.cfg.source)||!b.cfg.envelope.valid()||!validator.prepare(rate,fft,overlap,channels,s))return false;
            if(s.ratio==1.||s.maxCutDb==0.)continue;
            b.lo=next.bins; b.end=next.bins;
            for(unsigned k=0;k<next.bins;++k){double f=k*rate/fft;if(f>=s.lowHz&&f<=s.highHz){b.lo=std::min(b.lo,k);b.end=k+1;}}
            if(b.cfg.envelope.shape!=SpectralEnvelopeShape::region){
                // Evaluate the envelope over all representable bins. Bounds of
                // legacy regions never truncate the parametric depth function.
                b.lo=0;b.end=next.bins;
            }
            if(b.lo==b.end)continue;
            next.used[static_cast<unsigned>(b.cfg.source)]=true;next.used[0]=true;
            if constexpr(Optimized){
                for(unsigned j=0;j<i;++j){const auto& prior=next.bands[j];if(prior.leader==24&&prior.lo!=prior.end&&equivalent(b,prior)){b.leader=j;break;}}
                if(b.leader<24)continue; // identical deterministic state trajectory, including reset/fallback
                for(unsigned j=0;j<i;++j){auto& prior=next.bands[j];
                    if(prior.leader==24&&prior.detectorLeader==24&&prior.lo!=prior.end&&equivalentDetector(b,prior)){
                        b.detectorLeader=j;
                        prior.sharesDetector=true;
                        break;
                    }
                }
                if(b.detectorLeader==24||b.cfg.envelope.shape!=SpectralEnvelopeShape::region){b.slope=1.-1./s.ratio;b.geometry.resize(b.end-b.lo);
                    for(unsigned k=b.lo;k<b.end;++k){const unsigned a=k>s.radius?k-s.radius:0,d=k>s.guard?k-s.guard:0,e=std::min(next.bins,k+s.guard+1),z=std::min(next.bins,k+s.radius+1);b.geometry[k-b.lo]={a,d,e,z,d-a+z-e};}}

            }
            if(b.cfg.envelope.shape!=SpectralEnvelopeShape::region){b.envelope.resize(b.end-b.lo);for(unsigned k=b.lo;k<b.end;++k)b.envelope[k-b.lo]=b.cfg.envelope.weight(double(k)*rate/fft);}
            b.attack=-std::expm1(-1000.*next.h/(rate*s.attackMs));b.release=-std::expm1(-1000.*next.h/(rate*s.releaseMs));
            for(unsigned c=0;c<channels;++c){
                // Preallocate independent detector scratch for every parametric
                // non-alias lane so changing depth can split or join groups.
                if(b.detectorLeader==24||b.cfg.envelope.shape!=SpectralEnvelopeShape::region)b.goal[c].resize(b.end-b.lo);
                if constexpr(Optimized)if(b.cfg.envelope.shape!=SpectralEnvelopeShape::region)b.smoothed[c].resize(b.end-b.lo);
                b.state[c].resize(b.end-b.lo);
            }
        }
        for(unsigned c=0;c<channels;++c){next.combined[c].resize(next.bins);for(unsigned j=0;j<3;++j)if(next.used[j]){next.levels[j].db[c].resize(next.bins);next.levels[j].prefix[c].resize(next.bins+1);}}
        *this=std::move(next);return true;
    }
    // Geometry and alias ownership are fixed for the prepared lifetime.
    std::array<unsigned,24> timingLeaders() const noexcept {
        std::array<unsigned,24> result{};for(unsigned i=0;i<24;++i)result[i]=bands[i].leader;return result;
    }
    // Audio owner, between frames only. Preserve every per-bin state.
    bool canAdoptTiming() const noexcept {return n&&!frameActive;}
    // Detach before returning the previous reader slot to the producer.
    void detachLiveEnvelopes() noexcept {for(auto& b:bands)b.liveEnvelope=nullptr;}
    // The caller retains ownership of immutable mask storage until detachment.
    bool adoptTiming(const SpectralTimingFrame& f,const std::array<std::vector<double>,24>* masks=nullptr) noexcept {
        if(!n||frameActive)return false;
        if constexpr(!Optimized)if(f.regroup)return false;
        std::array<bool,24> shared{};
        for(unsigned i=0;i<24;++i){
            if(!std::isfinite(f.attack[i])||f.attack[i]<=0.||f.attack[i]>1.||!std::isfinite(f.release[i])||f.release[i]<=0.||f.release[i]>1.)return false;
            if(masks&&(*masks)[i].size()!=bands[i].envelope.size())return false;
            const auto leader=bands[i].leader;
            if(leader<24&&(f.attack[i]!=f.attack[leader]||f.release[i]!=f.release[leader]))return false;
            if(f.regroup){
                const auto& b=bands[i];const auto d=f.depth[i];const auto j=f.detectorLeader[i];
                const bool adjustable=b.cfg.enabled&&b.cfg.envelope.shape!=SpectralEnvelopeShape::region&&b.lo!=b.end;
                if(!std::isfinite(d)||d<0.||d>30.||(!adjustable&&d!=b.cfg.dynamics.maxCutDb)||(adjustable&&d==0.))return false;
                if(leader<24&&d!=f.depth[leader])return false;
                if(j!=24){
                    if(!adjustable||leader<24||j>=i||bands[j].leader<24||f.detectorLeader[j]!=24||
                       d!=f.depth[j]||!equivalentDetector(b,bands[j],false))return false;
                    shared[j]=true;
                }
            }
        }
        for(unsigned i=0;i<24;++i){bands[i].attack=f.attack[i];bands[i].release=f.release[i];if(masks)bands[i].liveEnvelope=(*masks)[i].empty()?nullptr:(*masks)[i].data();}
        if(f.regroup)for(unsigned i=0;i<24;++i){auto& b=bands[i];b.cfg.dynamics.maxCutDb=f.depth[i];b.detectorLeader=f.detectorLeader[i];b.sharesDetector=shared[i];}
        return true;
    }
    bool uses(KeySource s) const noexcept {return validKeySource(s)&&used[static_cast<unsigned>(s)];}
    void reset() noexcept {frameActive=false;frameSources={};for(auto& b:bands){b.peak=0.;b.effective=KeySource::internal;for(auto& s:b.state)std::fill(s.begin(),s.end(),0.);}for(auto& s:combined)std::fill(s.begin(),s.end(),0.);}
    double attenuation(unsigned c,unsigned k) const noexcept {return c<width&&k<bins?combined[c][k]:0.;}
    double bandAttenuation(unsigned i,unsigned c,unsigned k) const noexcept {if(i>=24||c>=width)return 0.;const auto& b=representative(i);return k>=b.lo&&k<b.end?b.state[c][k-b.lo]:0.;}
    double peak(unsigned i) const noexcept {return i<24?representative(i).peak:0.;}
    KeySource effectiveSource(unsigned i) const noexcept {return i<24?representative(i).effective:KeySource::internal;}
    // Split frame transaction for the staged engine. Single audio owner only;
    // call begin, calibrate each source, all bands in order, then finish.
    // Frame pointers remain valid until finish. No live prepare/reset mid-frame.
    bool beginFrame(SpectralFrame f,SpectralFrame pre={},SpectralFrame external={}) noexcept {
        frameActive=valid(f)&&used[0];if(!frameActive)return false;
        frameSources={f,pre,external};
        frameAvailable={true,valid(pre,true)&&pre.index==f.index,valid(external,true)&&external.index==f.index};
        for(unsigned c=0;c<width;++c)std::fill(combined[c].begin(),combined[c].end(),0.);
        return true;
    }
    void calibrateSource(unsigned j) noexcept {
        if(frameActive&&j<3&&used[j]&&frameAvailable[j])calibrate(j,frameSources[j]);
    }
    void processBand(unsigned i) noexcept {
        if(!frameActive||i>=24)return;
        auto& b=bands[i];if(b.lo==b.end||b.leader<24)return;
            const auto& s=b.cfg.dynamics;const unsigned wanted=static_cast<unsigned>(b.cfg.source),src=frameAvailable[wanted]?wanted:0;
            b.effective=static_cast<KeySource>(src);b.peak=0.;
            if constexpr(Optimized){if(b.detectorLeader<24){
                const auto& prior=bands[b.detectorLeader];
                for(unsigned c=0;c<width;++c)for(unsigned k=0;k<b.end-b.lo;++k)applyGoal(b,c,k,prior.smoothed[c][k]);
                return;
            }}
            const auto& lev=levels[src];
            for(unsigned c=0;c<width;++c){const auto& l=lev.db[c];const auto& p=lev.prefix[c];auto& t=b.goal[c];
                if constexpr(Optimized){
                    for(unsigned k=b.lo;k<b.end;++k){const auto& g=b.geometry[k-b.lo];const double base=g.count?(p[g.d]-p[g.a]+p[g.z]-p[g.e])/g.count:l[k];t[k-b.lo]=l[k]>=s.gateDb?std::clamp((l[k]-base-s.prominenceDb)*b.slope,0.,s.maxCutDb):0.;}
                }else for(unsigned k=b.lo;k<b.end;++k){const unsigned a=k>s.radius?k-s.radius:0,d=k>s.guard?k-s.guard:0,e=std::min(bins,k+s.guard+1),z=std::min(bins,k+s.radius+1),count=d-a+z-e;
                    const double base=count?(p[d]-p[a]+p[z]-p[e])/count:l[k];t[k-b.lo]=l[k]>=s.gateDb?std::clamp((l[k]-base-s.prominenceDb)*(1.-1./s.ratio),0.,s.maxCutDb):0.;}
            }
            const unsigned size=b.end-b.lo;
            if(width==2&&s.link>0.)for(unsigned k=0;k<size;++k){double m=std::max(b.goal[0][k],b.goal[1][k]);for(unsigned c=0;c<2;++c)b.goal[c][k]=s.link==1.?m:b.goal[c][k]+(m-b.goal[c][k])*s.link;}
            if constexpr(Optimized){for(unsigned c=0;c<width;++c){if(b.sharesDetector)smoothDispatch<true>(b,c);else smoothDispatch(b,c);}}
            else for(unsigned c=0;c<width;++c)for(unsigned k=0;k<size;++k){double total=0.,weight=0.;const unsigned lo=k>s.smooth?k-s.smooth:0,hi=std::min(size-1,k+s.smooth);
                for(unsigned j=lo;j<=hi;++j){double w=s.smooth+1.-std::abs(double(j)-k);total+=w*b.goal[c][j];weight+=w;}
                double goal=std::clamp(total/weight,0.,s.maxCutDb);if(!b.envelope.empty())goal*=b.envelope[k];auto& a=b.state[c][k];a+=(goal-a)*(goal>a?b.attack:b.release);if(a<1e-12)a=0.;b.peak=std::max(b.peak,a);auto& out=combined[c][b.lo+k];out=std::max(out,a);}
    }
    void finishFrame() noexcept {
        if(!frameActive)return;
        auto f=frameSources[0];
        for(unsigned c=0;c<width;++c)for(unsigned k=0;k<bins;++k)if(combined[c][k]>0.)f.channels[c][k]*=std::pow(10.,-combined[c][k]/20.);
        frameActive=false;frameSources={};
    }
    void process(SpectralFrame f,SpectralFrame pre={},SpectralFrame external={}) noexcept {
        if(!beginFrame(f,pre,external))return;
        for(unsigned j=0;j<3;++j)calibrateSource(j);
        for(unsigned i=0;i<24;++i)processBand(i);
        finishFrame();
    }
};

using SpectralMultiDynamics=SpectralMultiDynamicsT<false>;
using OptimizedSpectralMultiDynamics=SpectralMultiDynamicsT<true>;
template<bool Optimized=false>
class SpectralMultiEngineT {
    SpectralWola wola;SpectralMultiDynamicsT<Optimized> dynamics;std::array<SpectralKeyAnalysis,2> key;
    unsigned width=0,hopPos=0;
public:
    bool prepare(double fs,unsigned fft,unsigned overlap,unsigned channels,const SpectralBandConfiguration& cfg){
        SpectralMultiEngineT next;if(!next.dynamics.prepare(fs,fft,overlap,channels,cfg)||!next.wola.prepare(fs,fft,overlap,channels))return false;
        next.width=channels;for(unsigned i=0;i<2;++i)if(next.dynamics.uses(static_cast<KeySource>(i+1))&&!next.key[i].prepare(fft))return false;
        *this=std::move(next);return true;
    }
    unsigned latency() const noexcept {return wola.latency();}
    unsigned channels() const noexcept {return width;}
    unsigned fftSize() const noexcept {return wola.fftSize();}
    std::uint64_t frameCount() const noexcept {return wola.frameCount();}
    const SpectralMultiDynamicsT<Optimized>& telemetry() const noexcept {return dynamics;}
    void reset() noexcept {wola.reset();dynamics.reset();for(auto& a:key)a.reset();hopPos=0;}
    bool process(double* l,double* r,std::size_t count,const KeyPair* keys=nullptr) noexcept {
        if(!count)return true;
        if(!width||!l||(width==2&&(!r||l==r)))return false;
        const unsigned hop=wola.hopSize();
        for(std::size_t i=0;i<count;){const auto len=std::min<std::size_t>(count-i,hop-hopPos);
            for(std::size_t j=0;j<len;++j){const KeyPair k=keys?keys[i+j]:KeyPair{};key[0].push(k.pre);key[1].push(k.external);}
            auto fn=[&](SpectralFrame f) noexcept {dynamics.process(f,key[0].analyse(f),key[1].analyse(f));};
            if(!wola.process(l+i,width==2?r+i:nullptr,len,fn))return false;
            hopPos=(hopPos+static_cast<unsigned>(len))%hop;i+=len;
        }return true;
    }
    bool processHistory(double* l,double* r,unsigned count,const dsp::SidechainHistory& history,int prefixLatency,int offset=0) noexcept {
        using H=dsp::SidechainHistory;
        if(!width||!l||(width==2&&(!r||l==r))||prefixLatency<0||prefixLatency>H::maxDelay||offset<0||offset>H::maxChunk||count>static_cast<unsigned>(H::maxChunk-offset))return false;
        std::array<KeyPair,128> keys{};
        for(unsigned i=0;i<count;){const unsigned len=std::min<unsigned>(count-i,keys.size());
            for(unsigned j=0;j<len;++j){auto p=history.read(H::Source::pre,prefixLatency,offset+static_cast<int>(i+j));auto e=history.read(H::Source::external,prefixLatency,offset+static_cast<int>(i+j));keys[j]={{p.left,p.right,p.channels},{e.left,e.right,e.channels}};}
            if(!process(l+i,width==2?r+i:nullptr,len,keys.data()))return false;
            i+=len;
        }return true;
    }
};
using SpectralMultiEngine=SpectralMultiEngineT<false>;
using OptimizedSpectralMultiEngine=SpectralMultiEngineT<true>;
}
