#pragma once
#include "../Chain/ModuleChain.h"
#include "ThreeBandDualPhaseCore.h"
#include "../../Parameters.h"
#include <atomic>

namespace synthcat::dsp {
// Policy is latched by prepare. Live mode requests are observed at block boundaries.
// IIR cutoffs are live; FIR cutoffs remain fixed. Chain owns raw bypass.
class ThreeBandModule final : public ProcessingModule {
public:
    using Mode=dynamics::ThreeBandRoutingCore::Mode;
    explicit ThreeBandModule(Mode mode,juce::AudioProcessorValueTreeState& state,bool selectable=false) noexcept : fixedMode(mode),selected(mode) {
        namespace id=synthcat::params::id;
        for(std::size_t k=0;k<band.size();++k)for(std::size_t j=0;j<band[k].size();++j)
            band[k][j]=state.getRawParameterValue(id::multibandBand[k][j]);
        for(std::size_t k=0;k<sourceParams.size();++k)sourceParams[k]=state.getRawParameterValue(id::multibandDetectorSource[k]);
        globalMix=state.getRawParameterValue(id::multibandMix);
        if(selectable){phase=state.getRawParameterValue(id::multibandPhase);policy=state.getRawParameterValue(id::multibandLatencyPolicy);}
        if(selectable||selected==Mode::minimumPhase){low=state.getRawParameterValue(id::multibandLowCut);high=state.getRawParameterValue(id::multibandHighCut);}
    }
    void prepare(double fs,int maxBlock,int channels) override {
        active.store(-1,std::memory_order_release);activePolicy.store(-1,std::memory_order_release);
        selected=requested();live=read(policy,0.)>=.5;
        ready=std::isfinite(fs)&&fs>=44100.&&fs<=192000.&&maxBlock>0&&maxBlock<=2048&&(channels==1||channels==2);
        if(ready&&live){
            // Prepare both before entering streaming; free inactive old engine off the audio thread.
            core=dynamics::ThreeBandRoutingCore{};
            ready=dual.prepare(fs,channels,selected,lowCut(),highCut(),256,settings(),mixSettings(),false,5.,true,sources());
        }else if(ready){
            dual=dynamics::ThreeBandDualPhaseCore{};
            ready=core.prepare(fs,channels,selected,selected==Mode::minimumPhase?lowCut():180.,selected==Mode::minimumPhase?highCut():2500.,256,settings(),mixSettings(),false,true,sources());
        }
        history.prepare(ready?fs:0.);
        if(ready){activePolicy.store(live?1:0,std::memory_order_release);publish();}
        else{core=dynamics::ThreeBandRoutingCore{};dual=dynamics::ThreeBandDualPhaseCore{};active.store(-2,std::memory_order_release);}
    }
    void reset() noexcept override {history.reset();if(ready){update();if(live)dual.reset();else core.reset();publish();}}
    int getLatencySamples() const noexcept override {return ready?static_cast<int>(live?dual.latencySamples():core.latencySamples()):0;}
    bool usesSidechain() const noexcept override {return true;}
    void process(float* const* channels,int nc,int count) noexcept override {processImpl(channels,nc,count,nullptr);}
    void processWithSidechain(float* const* channels,int nc,int count,const SidechainContext& context) noexcept override {processImpl(channels,nc,count,&context);}
private:
    void processImpl(float* const* channels,int nc,int count,const SidechainContext* context) noexcept {
        const auto key=[&](int i){using Keys=dynamics::ThreeBandRoutingCore::Keys;
            return context?Keys{context->read(SidechainHistory::Source::pre,i),context->read(SidechainHistory::Source::external,i)}:Keys{};};
        if(ready&&count>0){update();if(live){
            // Continuous timeline of the requested engine; a bin straddling a request
            // aggregates both engines in time order, not the mixed signal.
            auto* ih=selected==Mode::minimumPhase?&history:nullptr;
            auto* fh=selected==Mode::linearPhase?&history:nullptr;
            (void)dual.processBlockWithKeys(channels,nc,count,key,ih,fh);publish();
        }else (void)core.processBlockWithKeys(channels,nc,count,key,&history);}
    }
public:
    int activePhase() const noexcept {return active.load(std::memory_order_acquire);}
    int activeLatencyPolicy() const noexcept {return activePolicy.load(std::memory_order_acquire);}
    bool readHistory(dynamics::ThreeBandHistory::Snapshot& out,bool reusePrevious=false)const noexcept {return history.read(out,reusePrevious);}
    bool readTelemetry(dynamics::ThreeBandHistory::Latest& out)const noexcept {return history.readLatest(out);}
private:
    static_assert(std::atomic<float>::is_always_lock_free,"APVTS values must be lock-free");
    using Param=const std::atomic<float>*;
    static double read(Param p,double fallback) noexcept {const double x=p?p->load(std::memory_order_relaxed):fallback;return std::isfinite(x)?x:fallback;}
    dynamics::ThreeBandRoutingCore::Sources sources()const noexcept{
        using Source=dynamics::ThreeBandDetectorSources::Source;
        dynamics::ThreeBandRoutingCore::Sources s{};
        for(std::size_t k=0;k<s.size();++k){const auto v=read(sourceParams[k],0.);s[k]=v>=1.5?Source::external:v>=.5?Source::pre:Source::internal;}
        return s;
    }
    double lowCut()const noexcept{return std::clamp(read(low,180.),150.,800.);}
    double highCut()const noexcept{return std::clamp(read(high,2500.),1500.,8000.);}
    std::array<dynamics::ThreeBandSettings,3> settings()const noexcept {
        namespace id=synthcat::params::id;std::array<dynamics::ThreeBandSettings,3> out{};
        for(std::size_t k=0;k<out.size();++k){const auto& b=band[k];out[k]={{read(b[id::threshold],-18),read(b[id::ratio],2),read(b[id::knee],6),read(b[id::attack],10),read(b[id::release],100)},read(b[id::detector],0)>=.5?dynamics::DetectorMode::RMS:dynamics::DetectorMode::Peak,read(b[id::stereoLink],100)/100.};}return out;
    }
    dynamics::ThreeBandMixSettings mixSettings()const noexcept {
        namespace id=synthcat::params::id;dynamics::ThreeBandMixSettings out;out.mix=read(globalMix,100)/100.;
        for(std::size_t k=0;k<out.bands.size();++k){const auto& b=band[k];out.bands[k]={read(b[id::makeup],0),read(b[id::mix],100)/100.,read(b[id::solo],0)>=.5,read(b[id::mute],0)>=.5};}return out;
    }
    Mode requested()const noexcept{return phase?(read(phase,0.)>=.5?Mode::linearPhase:Mode::minimumPhase):fixedMode;}
    void publish()noexcept{active.store(live&&dual.transitioning()?2:selected==Mode::linearPhase?1:0,std::memory_order_release);}
    void update() noexcept {
        if(live){const auto target=requested();if(target!=selected){selected=target;dual.request(target);}
            dual.setSources(sources());dual.setDynamicsTargets(settings());dual.setMixTargets(mixSettings());(void)dual.setIIRCutoffs(lowCut(),highCut());
        }else{core.setSources(sources());core.setDynamicsTargets(settings());core.setMixTargets(mixSettings());if(selected==Mode::minimumPhase)(void)core.setIIRCutoffs(lowCut(),highCut());}
    }
    static_assert(std::atomic<int>::is_always_lock_free,"Phase status must be lock-free");
    const Mode fixedMode;
    Mode selected;
    std::atomic<int> active{-1},activePolicy{-1};
    dynamics::ThreeBandRoutingCore core;
    dynamics::ThreeBandDualPhaseCore dual;
    dynamics::ThreeBandHistory history;
    std::array<std::array<Param,synthcat::params::id::bandControlCount>,3> band{};
    std::array<Param,3> sourceParams{};
    Param globalMix=nullptr,low=nullptr,high=nullptr,phase=nullptr,policy=nullptr;
    bool ready=false,live=false;
};
} // namespace synthcat::dsp
