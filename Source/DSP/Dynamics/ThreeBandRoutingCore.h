#pragma once
#include "ThreeBandMixCore.h"
#include "ThreeBandHistory.h"
#include "ThreeBandCrossoverMinimumPhase.h"
#include "ThreeBandCrossoverDynamicFIRStaggered.h"
#include <memory>
#include "ThreeBandIIRDetectorBank.h"
#include "ThreeBandFIRDetectorBank.h"

namespace synthcat::dynamics {
// Integration candidate only. Prepare/mode switch and reset require both owners stopped.
// Processing owner controls all ramps and IIR cutoff; sole non-audio producer submits FIR banks.
class ThreeBandRoutingCore {
public:
    enum class Mode { minimumPhase, linearPhase };
    struct Frame { float left=0.f,right=0.f; };
    using Sources=ThreeBandDetectorSources::Sources;
    struct Keys { dsp::SidechainHistory::Sample pre{}, external{}; };
    bool prepare(double fs,int channels,Mode mode,double low=180.,double high=2500.,std::size_t p=256,
                 const std::array<ThreeBandSettings,3>& dynamics={},ThreeBandMixSettings mix={},bool rawBypass=false,
                 bool enableSidechain=false,Sources sources={}) {
        if((channels!=1&&channels!=2)||(mode!=Mode::minimumPhase&&mode!=Mode::linearPhase))return false;
        ThreeBandRoutingCore next;
        if(!next.iir.prepare(fs,low,high))return false; // validates rate/cutoffs for either mode
        if(enableSidechain){
            if(mode==Mode::linearPhase){next.firKeys=std::make_unique<ThreeBandFIRDetectorBank>();if(!next.firKeys->prepare(fs,channels,low,high,p,sources))return false;}
            else {next.iirKeys=std::make_unique<ThreeBandIIRDetectorBank>();if(!next.iirKeys->prepare(fs,channels,low,high,sources))return false;}
        }else if(mode==Mode::linearPhase){next.fir=std::make_unique<ThreeBandCrossoverDynamicFIRStaggered>();if(!next.fir->prepare(fs,low,high,p))return false;}
        next.nc=channels;next.selected=mode;next.rate=fs;next.rampLength=static_cast<unsigned>(std::llround(fs*.020));
        next.delay.resize(next.latencySamples()+1);
        for(std::size_t k=0;k<3;++k)next.comp[k].configure(fs,dynamics[k].dynamics,30.);
        next.setDynamicsTargets(dynamics);next.setMixTargets(mix);next.setRawBypass(rawBypass);next.reset();
        *this=std::move(next);return true;
    }
    std::size_t latencySamples() const noexcept {return firKeys?firKeys->latencySamples():fir?fir->latencySamples():0;}
    Mode mode()const noexcept{return selected;}
    bool setIIRCutoffs(double low,double high)noexcept{return nc&&selected==Mode::minimumPhase&&(iirKeys?iirKeys->setTargets(low,high):iir.setTargets(low,high));}
    void setSources(Sources s)noexcept{if(iirKeys)iirKeys->setSources(s);if(firKeys)firKeys->setSources(s);}
    bool submitFIRCutoffs(double low,double high){return fir&&fir->submit(low,high);}
    void setDynamicsTargets(const std::array<ThreeBandSettings,3>& s) noexcept {
        if(!nc)return;
        for(std::size_t k=0;k<3;++k){const auto& d=s[k].dynamics;auto& a=ctrl[k];
            const std::array<double,5> key{d.thresholdDb,d.ratio,d.kneeDb,d.attackMs,d.releaseMs};
            if(!curveCached[k]||key!=curveKeys[k]){
                const auto c=CompressorCore::prepareCurve(rate,d);
                const std::array<double,5> v{c.threshold,c.slope,c.knee,c.attack,c.release};
                for(std::size_t j=0;j<v.size();++j)a[j].set(v[j],rampLength);
                curveKeys[k]=key;curveCached[k]=true;
            }
            a[5].set(s[k].mode==DetectorMode::RMS?1.:0.,rampLength);a[6].set(bounded(s[k].link,0.,1.,1.),rampLength);
        }
    }
    // Local bypass is phase-matched (IIR all-pass), NOT a raw null bypass.
    void setMixTargets(const ThreeBandMixSettings& s) noexcept {
        if(!nc)return;
        bool solo=false;for(const auto& b:s.bands)solo|=b.solo;
        for(std::size_t k=0;k<3;++k){const auto& b=s.bands[k];const double db=bounded(b.makeupDb,-24.,24.,0.);if(!makeupCached[k]||db!=makeupKeys[k]){makeup[k].set(std::pow(10.,db/20.),rampLength);makeupKeys[k]=db;makeupCached[k]=true;}bandMix[k].set(bounded(b.mix,0.,1.,1.),rampLength);audible[k].set(!b.mute&&(!solo||b.solo)?1.:0.,rampLength);}
        wet.set(bounded(s.mix,0.,1.,1.),rampLength);enabled.set(s.bypass?0.:1.,rampLength);
    }
    // Separate outer bypass. IIR transitions can interfere with raw phase; endpoints exact.
    void setRawBypass(bool bypass)noexcept{if(nc)raw.set(bypass?0.:1.,rampLength);}
    void reset()noexcept{
        if(!nc)return;
        if(firKeys)firKeys->reset();else if(iirKeys)iirKeys->reset();else if(fir)fir->reset();else iir.reset();
        std::fill(delay.begin(),delay.end(),Frame{});pos=0;
        for(std::size_t k=0;k<3;++k){comp[k].reset();for(auto& r:ctrl[k])r.snap();comp[k].setCurve(curve(ctrl[k]));makeup[k].snap();bandMix[k].snap();audible[k].snap();}
        wet.snap();enabled.snap();raw.snap();
    }
    Frame process(float l,float r,ThreeBandHistory* history=nullptr)noexcept{return processWithKeys(l,r,Keys{},history);}
    Frame processWithKeys(float l,float r,Keys keys,ThreeBandHistory* history=nullptr)noexcept{
        if(!nc)return {};
        l=finite(l);r=nc==1?l:finite(r);
        delay[pos]={l,r};if(++pos==delay.size())pos=0;const auto dry=delay[pos];
        std::array<double,3> x{},y{};
        ThreeBandDetectorSources::Bands detector{};
        if(iirKeys||firKeys){
            const auto unpack=[&](const auto& b){for(std::size_t k=0;k<3;++k){x[k]=b.programme[k][0];y[k]=b.programme[k][1];}detector=b.detector;};
            if(iirKeys)unpack(iirKeys->process(l,r,keys.pre,keys.external));
            else unpack(firKeys->process(l,r,keys.pre,keys.external));
        }else if(fir){auto b=fir->process(l,r);x={b.left.low,b.left.mid,b.left.high};y={b.right.low,b.right.mid,b.right.high};}
        else{auto b=iir.process(l,r);x={b.left.low,b.left.mid,b.left.high};y={b.right.low,b.right.mid,b.right.high};}
        if(nc==1)y=x; // mono must not inherit staggered numerical differences
        if(!iirKeys&&!firKeys)for(std::size_t k=0;k<3;++k)detector[k]={x[k],y[k]};
        double wl=0.,wr=0.;bool nl=true,nr=true;
        std::array<double,3> gainL{},gainR{},minimumGain{};
        for(std::size_t k=0;k<3;++k){auto& a=ctrl[k];if(a[0].remaining||a[1].remaining||a[2].remaining||a[3].remaining||a[4].remaining)comp[k].setCurve(curve(a));
            const auto g=comp[k].processBlend(detector[k][0],detector[k][1],a[5].next(),a[6].next());const double m=bandMix[k].next(),v=makeup[k].next(),mask=audible[k].next();
            const double gl=mask*((1.-m)+m*g.left*v),gr=mask*((1.-m)+m*g.right*v);wl+=x[k]*gl;wr+=y[k]*gr;nl&=gl==1.;nr&=gr==1.;
            if(history){gainL[k]=gl;gainR[k]=gr;minimumGain[k]=std::min(g.left,g.right);}}
        if(history)history->push(x,y,gainL,gainR,minimumGain);
        const bool linear=selected==Mode::linearPhase;
        const double dl=linear?dry.left:x[0]+x[1]+x[2],dr=linear?dry.right:y[0]+y[1]+y[2];
        const double w=wet.next()*enabled.next(),a=raw.next();
        return {render(dry.left,dl,wl,w,a,nl),render(dry.right,dr,wr,w,a,nr)};
    }
    bool processBlock(float* const* ch,int channels,int count,ThreeBandHistory* history=nullptr)noexcept{
        return processBlockWithKeys(ch,channels,count,[](int){return Keys{};},history);
    }
    template<class Provider> bool processBlockWithKeys(float* const* ch,int channels,int count,Provider&& provider,ThreeBandHistory* history=nullptr)noexcept{
        if(!nc||channels!=nc||count<0||count>2048)return false;
        if(!count)return true;
        if(!ch||!ch[0]||(nc==2&&(!ch[1]||ch[0]==ch[1])))return false;
        for(int i=0;i<count;++i){auto f=processWithKeys(ch[0][i],nc==2?ch[1][i]:ch[0][i],provider(i),history);ch[0][i]=f.left;if(nc==2)ch[1][i]=f.right;}return true;
    }
private:
    struct Ramp{double value=0.,target=0.,step=0.;unsigned remaining=0;void set(double x,unsigned n)noexcept{if(x!=target){target=x;remaining=n;step=(x-value)/n;}}void snap()noexcept{value=target;remaining=0;step=0.;}double next()noexcept{if(remaining&&--remaining==0)snap();else if(remaining)value+=step;return value;}};
    static CompressorCore::Curve curve(std::array<Ramp,7>& a)noexcept{return {a[0].next(),a[1].next(),a[2].next(),a[3].next(),a[4].next()};}
    static double bounded(double x,double lo,double hi,double fallback)noexcept{return std::isfinite(x)?std::clamp(x,lo,hi):fallback;}
    static float finite(float x)noexcept{return std::isfinite(x)?x:0.f;}
    static float render(float rawDry,double matched,double processed,double wetWeight,double active,bool neutral)noexcept{
        if(active==0.)return rawDry;
        const double local=wetWeight==0.||neutral?matched:wetWeight==1.?processed:matched*(1.-wetWeight)+processed*wetWeight;
        const double out=active==1.?local:double(rawDry)*(1.-active)+local*active;
        constexpr double max=std::numeric_limits<float>::max();return static_cast<float>(std::clamp(out,-max,max));
    }
    std::unique_ptr<ThreeBandIIRDetectorBank> iirKeys;
    std::unique_ptr<ThreeBandFIRDetectorBank> firKeys;
    ThreeBandCrossoverMinimumPhase iir;
    std::unique_ptr<ThreeBandCrossoverDynamicFIRStaggered> fir;
    std::array<std::array<double,5>,3> curveKeys{};std::array<double,3> makeupKeys{};
    std::array<bool,3> curveCached{},makeupCached{};
    std::array<StereoCompressorCore,3> comp{};std::array<std::array<Ramp,7>,3> ctrl{};
    std::array<Ramp,3> makeup{},bandMix{},audible{};Ramp wet,enabled,raw;
    std::vector<Frame> delay;std::size_t pos=0;double rate=48000.;unsigned rampLength=960;int nc=0;Mode selected=Mode::minimumPhase;
};
} // namespace synthcat::dynamics
