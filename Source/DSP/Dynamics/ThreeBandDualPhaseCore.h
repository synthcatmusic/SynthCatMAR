#pragma once
#include "ThreeBandRoutingCore.h"

namespace synthcat::dynamics {
// Experimental: both engines run continuously; align IIR input with FIR output time.
// Single processing owner; prepare only while stopped. No host latency changes.
// A linear crossfade is continuous, NOT guaranteed free of phase cancellations.
class ThreeBandDualPhaseCore {
public:
    using Mode=ThreeBandRoutingCore::Mode;
    using Frame=ThreeBandRoutingCore::Frame;
    using Keys=ThreeBandRoutingCore::Keys;
    using Sources=ThreeBandRoutingCore::Sources;
    bool prepare(double fs,int channels,Mode initial,double low=180.,double high=2500.,std::size_t p=256,
                 const std::array<ThreeBandSettings,3>& dynamics={},ThreeBandMixSettings mix={},
                 bool rawBypass=false,double switchMs=5.,bool enableSidechain=false,Sources sources={}) {
        if((initial!=Mode::minimumPhase&&initial!=Mode::linearPhase)||!std::isfinite(switchMs)||switchMs<1.||switchMs>100.)return false;
        ThreeBandDualPhaseCore next;
        if(!next.iir.prepare(fs,channels,Mode::minimumPhase,low,high,p,dynamics,mix,rawBypass,enableSidechain,sources)
           ||!next.fir.prepare(fs,channels,Mode::linearPhase,180.,2500.,p,dynamics,mix,rawBypass,enableSidechain,sources))return false;
        next.delay.resize(next.fir.latencySamples()+1);next.nc=channels;
        next.duration=static_cast<unsigned>(std::llround(fs*switchMs*.001));
        next.target=initial;next.reset();*this=std::move(next);return true;
    }
    std::size_t latencySamples()const noexcept{return nc?fir.latencySamples():0;}
    void request(Mode mode) noexcept {if(nc&&(mode==Mode::minimumPhase||mode==Mode::linearPhase)&&mode!=target){target=mode;remaining=duration;step=(targetWeight()-weight)/duration;}}
    Mode requestedMode()const noexcept{return target;}
    bool transitioning()const noexcept{return remaining!=0;}
    double linearWeight()const noexcept{return weight;}
    void setDynamicsTargets(const std::array<ThreeBandSettings,3>& s)noexcept{iir.setDynamicsTargets(s);fir.setDynamicsTargets(s);}
    void setMixTargets(const ThreeBandMixSettings& s)noexcept{iir.setMixTargets(s);fir.setMixTargets(s);}
    bool setIIRCutoffs(double l,double h)noexcept{return iir.setIIRCutoffs(l,h);}
    void setSources(Sources s)noexcept{iir.setSources(s);fir.setSources(s);}
    void setRawBypass(bool b)noexcept{iir.setRawBypass(b);fir.setRawBypass(b);}
    void reset()noexcept{if(!nc)return;iir.reset();fir.reset();std::fill(delay.begin(),delay.end(),Delayed{});pos=0;weight=targetWeight();remaining=0;step=0.;}
    Frame process(float l,float r,ThreeBandHistory* iirHistory=nullptr,ThreeBandHistory* firHistory=nullptr)noexcept{
        return processWithKeys(l,r,Keys{},iirHistory,firHistory);
    }
    Frame processWithKeys(float l,float r,Keys keys,ThreeBandHistory* iirHistory=nullptr,ThreeBandHistory* firHistory=nullptr)noexcept{
        if(!nc)return {};
        l=std::isfinite(l)?l:0.f;r=nc==1?l:std::isfinite(r)?r:0.f;
        delay[pos]={l,r,keys};if(++pos==delay.size())pos=0;const auto d=delay[pos];
        const auto a=iir.processWithKeys(d.left,d.right,d.keys,iirHistory),b=fir.processWithKeys(l,r,keys,firHistory);
        if(remaining&&--remaining==0)weight=targetWeight();else if(remaining)weight=std::clamp(weight+step,0.,1.);
        if(weight==0.)return a;
        if(weight==1.)return b;
        return {blend(a.left,b.left),blend(a.right,b.right)};
    }
    bool processBlock(float* const* ch,int channels,int count,ThreeBandHistory* ih=nullptr,ThreeBandHistory* fh=nullptr)noexcept{
        return processBlockWithKeys(ch,channels,count,[](int){return Keys{};},ih,fh);
    }
    template<class Provider> bool processBlockWithKeys(float* const* ch,int channels,int count,Provider&& provider,ThreeBandHistory* ih=nullptr,ThreeBandHistory* fh=nullptr)noexcept{
        if(!nc||channels!=nc||count<0||count>2048)return false;
        if(!count)return true;
        if(!ch||!ch[0]||(nc==2&&(!ch[1]||ch[0]==ch[1])))return false;
        for(int i=0;i<count;++i){const auto f=processWithKeys(ch[0][i],nc==2?ch[1][i]:ch[0][i],provider(i),ih,fh);ch[0][i]=f.left;if(nc==2)ch[1][i]=f.right;}return true;
    }
private:
    double targetWeight()const noexcept{return target==Mode::linearPhase?1.:0.;}
    float blend(float a,float b)const noexcept{return a==b?a:static_cast<float>((1.-weight)*double(a)+weight*double(b));}
    ThreeBandRoutingCore iir,fir;
    struct Delayed {float left=0.f,right=0.f;Keys keys{};};
    std::vector<Delayed> delay;std::size_t pos=0;int nc=0;
    Mode target=Mode::minimumPhase;unsigned duration=1,remaining=0;double weight=0.,step=0.;
};
} // namespace synthcat::dynamics
