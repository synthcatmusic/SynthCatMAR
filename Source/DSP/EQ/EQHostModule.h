#pragma once
#include "../Chain/ProcessingModule.h"
#include "HostHybridBridge.h"
#include "EQHostParameters.h"
#include "FixedEQHostControls.h"
#include "FixedLatencyEQModule.h"
#include "AutomaticEQHostControls.h"
#include "EQProgrammeCapture.h"
#include "EQAutoGain.h"
#include "EQAutoGainTransport.h"
#include "../LockFreeSnapshot.h"
#include <chrono>
#include <thread>
namespace synthcat::dsp {
// Experimental host bridge. Lifetime follows chain: stop control before
// prepare/destruction; releaseResources also stops it. Audio never waits.
class EQHostModule final : public ProcessingModule {
public:
    using Status = eq::AutomaticEQHostController::Status;
    explicit EQHostModule(juce::AudioProcessorValueTreeState& state,bool fixedTopology=false,bool automaticTopology=false):fixed(fixedTopology||automaticTopology),automatic(automaticTopology){
        if(automatic){autoGainBypass=state.getRawParameterValue(eq::hostBypassId);autoGainRaw=state.getRawParameterValue(eq::hostAutoGainId);budgetRaw=state.getRawParameterValue(eq::hostBudgetId);for(unsigned i=0;i<eq::slotCount;++i)nodeRaw[i]=state.getRawParameterValue(eq::spectralNodeModeId(i));programme.setEnabled(false);}
        phase=state.getRawParameterValue(eq::hostPhaseId);
        for(unsigned i=0;i<eq::slotCount;++i)for(unsigned j=0;j<eq::fieldCount;++j)raw[i][j]=state.getRawParameterValue(eq::bandParameterId(i,j));
        if(fixed){for(unsigned j=0;j<eq::fixedFieldCount;++j)fixedRaw[j]=state.getRawParameterValue(eq::fixedFields[j].id);
            for(unsigned i=0;i<eq::slotCount;++i)for(unsigned j=0;j<eq::spFieldCount;++j)spRaw[i][j]=state.getRawParameterValue(eq::spectralParameterId(i,j));}
    }
    ~EQHostModule() override{stopControl();}
    class StateRestoreScope {
    public:
        explicit StateRestoreScope(EQHostModule* p)noexcept:owner(p){if(owner)owner->restoreGate.begin();}
        ~StateRestoreScope(){if(owner)owner->restoreGate.end();}
        StateRestoreScope(const StateRestoreScope&)=delete;
        StateRestoreScope& operator=(const StateRestoreScope&)=delete;
    private: EQHostModule* const owner;
    };
    void stopControl() noexcept {autoGainAvailable.store(false,std::memory_order_release);cancelAutoGain();displayAvailable.store(false,std::memory_order_release);stop.store(true,std::memory_order_release);if(worker.joinable())worker.join();status.store(Status::stopped,std::memory_order_release);}
    void prepare(double sr,int,int channels) override {
        stopControl();ready=false;programme.reset();autoGainTransport={};
        if(channels!=1&&channels!=2){status.store(Status::unavailable);return;}
        width=static_cast<unsigned>(channels);
        if(!phase){status.store(Status::unavailable);return;}
        for(const auto& row:raw)for(auto* p:row)if(!p){status.store(Status::unavailable);return;}
        if(fixed){
            // Prepare is quiescent; never retain an old latent bank on rejection.
            fixedModule.reset();
            for(auto* p:fixedRaw)if(!p){status.store(Status::unavailable);return;}
            for(const auto& row:spRaw)for(auto* p:row)if(!p){status.store(Status::unavailable);return;}
            if(automatic){
                if(!budgetRaw){status.store(Status::unavailable);return;}
                for(auto* p:nodeRaw)if(!p){status.store(Status::unavailable);return;}
                auto controls=readAutomatic();
                if(!automaticController.prepare(sr,width,controls)){status.store(automaticController.getStatus());return;}
                programme.prepare(sr,width,automaticController.latencySamples());
                try{
                    if(!autoGain)autoGain=std::make_unique<eq::EQAutoGain>();
                    autoGainAvailable.store(autoGain->prepare(sr,width,automaticController.latencySamples()),std::memory_order_release);
                }catch(...){autoGainAvailable.store(false,std::memory_order_release);}
                ready=true;displayAvailable.store(true,std::memory_order_release);status.store(Status::ready,std::memory_order_release);stop.store(false,std::memory_order_release);
                try{worker=std::thread([this]{runAutomatic();});}catch(...){status.store(Status::unavailable,std::memory_order_release);}
                return;
            }
            auto controls=readFixed();
            eq::FixedEQConfiguration c;
            if(!eq::decodeFixedHostControls(controls,sr,width,c)){status.store(Status::rejected);return;}
            try{auto next=std::make_unique<FixedLatencyEQModule>(c);next->prepare(sr,256,channels);
                if(!next->isReady()){status.store(Status::unavailable);return;}
                fixedModule=std::move(next);ready=true;fixedRevision.fetch_add(1,std::memory_order_relaxed);status.store(Status::ready,std::memory_order_release);
            }catch(...){status.store(Status::unavailable);}
            return;
        }
        auto initial=read();eq::AdaptiveHybridConfiguration c;eq::PhaseMode m;
        const bool valid=eq::decodeHostControls(initial,width,c,m)&&bridge.prepare(sr,width,c,m);
        if(!valid&&!bridge.prepare(sr,width,eq::AdaptiveHybridConfiguration{})){status.store(Status::unavailable);return;}
        ready=true;status.store(valid?Status::ready:Status::rejected,std::memory_order_release);
        stop.store(false,std::memory_order_release);
        try{worker=std::thread([this,initial]{run(initial);});}
        catch(...){status.store(Status::unavailable,std::memory_order_release);}
    }
    void reset() noexcept override{if(ready){if(automatic){automaticController.reset();programme.reset();if(autoGain){autoGain->reset(autoGainTransport.token());publishAutoGain();}}else if(fixedModule)fixedModule->reset();else bridge.reset();}}
    int getLatencySamples() const noexcept override{return !ready?0:automatic?static_cast<int>(automaticController.latencySamples()):fixedModule?fixedModule->getLatencySamples():0;}
    bool usesSidechain() const noexcept override{return true;}
    void process(float* const* ch,int count,int n) noexcept override {
        if(ready){if(automatic){const bool capture=programme.before(ch,count,n);beginAutoGain(ch,count,n);automaticController.processFloat(ch,count,n,[](int,unsigned) noexcept{return eq::KeyPair{};});endAutoGain(ch,count,n);if(capture)programme.after(ch,count,n);}else if(fixedModule)fixedModule->process(ch,count,n);else bridge.processFloat(ch,count,n,[](int){return eq::KeyPair{};});}
    }
    void processWithSidechain(float* const* ch,int count,int n,const SidechainContext& context) noexcept override {
        if(ready&&automatic){const bool capture=programme.before(ch,count,n);beginAutoGain(ch,count,n);automaticController.processFloat(ch,count,n,[&](int i,unsigned extra) noexcept{using H=SidechainHistory;const auto p=context.readWithAdditionalLatency(H::Source::pre,i,extra),e=context.readWithAdditionalLatency(H::Source::external,i,extra);return eq::KeyPair{{p.left,p.right,p.channels},{e.left,e.right,e.channels}};});endAutoGain(ch,count,n);if(capture)programme.after(ch,count,n);return;}
        if(ready&&fixedModule){fixedModule->processWithSidechain(ch,count,n,context);return;}
        if(ready)bridge.processFloat(ch,count,n,[&](int i){using H=SidechainHistory;const auto p=context.read(H::Source::pre,i),e=context.read(H::Source::external,i);return eq::KeyPair{{p.left,p.right,p.channels},{e.left,e.right,e.channels}};});
    }
    bool tryReadProgramme(eq::EQProgrammeFrame& out) noexcept{return automatic&&getStatus()!=Status::stopped&&programme.read(out);}
    void setProgrammeEnabled(bool enabled) noexcept{if(automatic)programme.setEnabled(enabled);}
    std::uint64_t programmeToken() const noexcept{return programme.token();}
    std::uint64_t programmeEpoch() const noexcept{return programme.epoch();}
    bool tryReadDisplay(eq::EQDisplaySnapshot& out) noexcept{return automatic&&displayAvailable.load(std::memory_order_acquire)&&automaticController.tryReadDisplay(out)&&displayAvailable.load(std::memory_order_acquire);}
    void selectSpectralDetail(unsigned slot) noexcept {if(automatic)automaticController.selectSpectralDetail(slot);}
    Status getStatus() const noexcept{return status.load(std::memory_order_acquire);}
    unsigned appliedRevision() const noexcept{return automatic?static_cast<unsigned>(automaticController.activeBank().revision):fixed?fixedRevision.load(std::memory_order_acquire):bridge.appliedRevision();}
    // Accepted controls and active structural bank are different clocks.
    unsigned acceptedRevision() const noexcept{return automatic&&displayAvailable.load(std::memory_order_acquire)?automaticController.acceptedRevision():0u;}
    unsigned requestedBankRevision() const noexcept{return automatic?static_cast<unsigned>(automaticController.requestedBank().revision):0u;}
    // Message-thread-only controls; no parameter or state schema changes in 8.12d.
    std::uint64_t requestAutoGain() noexcept{
        if(!autoGainAvailable.load(std::memory_order_acquire))return 0;
        auto old=autoGainCommand.load(std::memory_order_acquire);
        const auto next=(old&~std::uint64_t(1))+3;
        return autoGainCommand.compare_exchange_strong(old,next,std::memory_order_acq_rel)?next:0;
    }
    void cancelAutoGain() noexcept{
        auto old=autoGainCommand.load(std::memory_order_acquire);
        while(!autoGainCommand.compare_exchange_weak(old,(old&~std::uint64_t(1))+2,std::memory_order_acq_rel)){}
    }
    // Applied gain belongs to APVTS; lifecycle changes only invalidate measurement.
    float getAutoGainDb() const noexcept{return autoGainRaw?autoGainRaw->load(std::memory_order_relaxed):0.f;}
    std::uint64_t getAutoGainCommand() const noexcept{return autoGainCommand.load(std::memory_order_acquire);}
    // Audio owner, once before ModuleChain splits a host callback into segments.
    void observeAutoGainTransport(std::uint64_t token,std::uint32_t count,bool eligible,std::optional<std::int64_t> position) noexcept {
        if(automatic)autoGainTransport.observe(token,count,eligible,position);
    }
    bool readAutoGain(eq::EQAutoGain::Result& out) noexcept{
        if(!autoGainAvailable.load(std::memory_order_acquire))return false;
        AutoGainPublication published;autoGainMailbox.read(published);out=published.result;
        if(out.token!=autoGainCommand.load(std::memory_order_acquire)||!autoGainAvailable.load(std::memory_order_acquire))return false;
        if(out.status==eq::EQAutoGain::Status::complete&&!autoGainEligible(published.revision))out.status=eq::EQAutoGain::Status::invalid;
        return true;
    }
private:
    struct AutoGainPublication {eq::EQAutoGain::Result result{};unsigned revision=0;};
    void publishAutoGain() noexcept{autoGainMailbox.beginWrite()={autoGain->read(),autoGainRevision};autoGainMailbox.publish();}
    bool autoGainEligible(unsigned revision) const noexcept {
        return revision!=0&&revision==automaticController.acceptedRevision()&&getStatus()==Status::ready&&
            automaticController.activeBank().revision==automaticController.requestedBank().revision&&
            autoGainBypass&&autoGainBypass->load(std::memory_order_relaxed)==0.f;
    }
    void beginAutoGain(float* const* ch,int count,int n) noexcept{
        if(!autoGainAvailable.load(std::memory_order_acquire))return;
        const auto token=autoGainTransport.token();
        const bool changed=token!=autoGain->read().token;
        if(changed)autoGainRevision=automaticController.acceptedRevision();
        const bool measuring=changed||autoGain->read().status==eq::EQAutoGain::Status::measuring;
        autoGain->before(ch,count,n,token,measuring&&autoGainTransport.valid()&&autoGainEligible(autoGainRevision));
    }
    void endAutoGain(float* const* ch,int count,int n) noexcept{
        if(!autoGainAvailable.load(std::memory_order_acquire))return;
        if(autoGain->read().status==eq::EQAutoGain::Status::measuring&&
            (!autoGainEligible(autoGainRevision)||autoGainCommand.load(std::memory_order_acquire)!=autoGain->read().token))
            autoGain->before(ch,count,n,autoGain->read().token,false);
        autoGain->after(ch,count,n,getAutoGainDb());
        if(autoGain->read().token!=publishedAutoGain.token||autoGain->read().status!=publishedAutoGain.status||
            autoGain->read().seconds-publishedAutoGain.seconds>=.1){
            publishedAutoGain=autoGain->read();publishAutoGain();
        }
    }
    eq::FixedHostControls readFixed()const noexcept{eq::FixedHostControls c;c.base=read();for(unsigned j=0;j<eq::fixedFieldCount;++j)c.global[j]=fixedRaw[j]->load(std::memory_order_relaxed);for(unsigned i=0;i<eq::slotCount;++i)for(unsigned j=0;j<eq::spFieldCount;++j)c.spectral[i][j]=spRaw[i][j]->load(std::memory_order_relaxed);return c;}
    eq::AutomaticHostControls readAutomatic()const noexcept{eq::AutomaticHostControls c;c.fixed=readFixed();for(unsigned i=0;i<eq::slotCount;++i)c.fixed.nodeModes[i]=nodeRaw[i]->load(std::memory_order_relaxed);c.budgetChoice=budgetRaw->load(std::memory_order_relaxed);return c;}
    void runAutomatic()noexcept{
        unsigned lastEpoch=0;
        while(!stop.load(std::memory_order_acquire)){
            std::this_thread::sleep_for(std::chrono::milliseconds(10));if(stop.load(std::memory_order_acquire))break;
            restoreGate.dispatch([this]()noexcept{return readAutomatic();},[&](const auto& c,unsigned epoch)noexcept{
                if(epoch!=lastEpoch){automaticController.resetObservation();lastEpoch=epoch;}
                automaticController.observe(c);status.store(automaticController.getStatus(),std::memory_order_release);
            });
        }
    }
    eq::HostControls read() const noexcept {eq::HostControls c;c.phase=phase->load(std::memory_order_relaxed);for(unsigned i=0;i<eq::slotCount;++i)for(unsigned j=0;j<eq::fieldCount;++j)c.bands[i][j]=raw[i][j]->load(std::memory_order_relaxed);return c;}
    void run(eq::HostControls last) noexcept {
        // Debounce: two consecutive 25 ms observations. Not a transaction
        // across APVTS parameters. Never read or mutate a ValueTree here.
        auto previous=last;unsigned lastEpoch=0;
        while(!stop.load(std::memory_order_acquire)){
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            if(stop.load(std::memory_order_acquire))break;
            restoreGate.dispatch([this]()noexcept{return read();},[&](const auto& c,unsigned epoch)noexcept{
                if(epoch!=lastEpoch){previous=last;lastEpoch=epoch;}
                if(c==last||!(c==previous)){previous=c;return;}
                eq::AdaptiveHybridConfiguration cfg;eq::PhaseMode mode;
                if(!eq::decodeHostControls(c,width,cfg,mode)){status.store(Status::rejected,std::memory_order_release);last=c;return;}
                const auto result=bridge.submit(cfg,mode);
                if(result!=eq::HostHybridBridge::Submit::busy){last=c;status.store(result==eq::HostHybridBridge::Submit::accepted?Status::ready:Status::rejected,std::memory_order_release);}
            });
        }
    }
    const bool fixed,automatic;
    std::atomic<float>* budgetRaw=nullptr;
    std::array<std::atomic<float>*,eq::slotCount> nodeRaw{};
    eq::AutomaticEQHostController automaticController;
    static_assert(eq::EQProgrammeCapture::maxDelay>=eq::AutomaticEQBridge::maxBudget);
    eq::EQProgrammeCapture programme;
    std::unique_ptr<eq::EQAutoGain> autoGain;
    eq::EQAutoGainTransport autoGainTransport;
    std::atomic<float>* autoGainBypass=nullptr,*autoGainRaw=nullptr;
    std::atomic<bool> autoGainAvailable{false};
    std::atomic<std::uint64_t> autoGainCommand{0};
    static_assert(std::atomic<float>::is_always_lock_free&&std::atomic<std::uint64_t>::is_always_lock_free);
    unsigned autoGainRevision=0;
    eq::EQAutoGain::Result publishedAutoGain{};
    TripleBuffer<AutoGainPublication> autoGainMailbox;
    eq::HostRestoreGate restoreGate;
    std::unique_ptr<FixedLatencyEQModule> fixedModule;
    std::array<std::atomic<float>*,eq::fixedFieldCount> fixedRaw{};
    std::array<std::array<std::atomic<float>*,eq::spFieldCount>,eq::slotCount> spRaw{};
    std::atomic<unsigned> fixedRevision{0};
    eq::HostHybridBridge bridge;
    std::atomic<float>* phase=nullptr;
    std::array<std::array<std::atomic<float>*,eq::fieldCount>,eq::slotCount> raw{};
    std::atomic<bool> stop{true},displayAvailable{false};std::atomic<Status> status{Status::stopped};std::thread worker;
    unsigned width=0;bool ready=false;
};
}
