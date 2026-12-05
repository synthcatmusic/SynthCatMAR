#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "ParameterTimeline.h"
#include <atomic>
#include <vector>

namespace synthcat::state {
// Editor session only. Off-message-thread callbacks merely invalidate the
// timeline; no history allocation, host notification or lock is added there.
class ParameterEditHistory final : private juce::AudioProcessorParameter::Listener {
public:
    // EQ preset transactions need exact raw values. Other controls use the
    // host-normalised value, so a legal snapped default and its initial
    // unsnapped APVTS representation do not invalidate a successful replay.
    using Snapshot=std::vector<float>;
    static bool usesRawSnapshot(const juce::RangedAudioParameter& p) noexcept {return p.paramID.startsWith("eq_");}
    using Result=ParameterHistoryResult;
    ~ParameterEditHistory(){stopSession();}
    void startSession(juce::AudioProcessor& owner,juce::AudioProcessorValueTreeState& apvts){
        stopSession();
        for(auto* parameter:owner.getParameters()){
            auto* p=dynamic_cast<juce::RangedAudioParameter*>(parameter);
            if(!p||p->getParameterIndex()!=int(parameters.size())){stopSession();return;}
            auto* raw=apvts.getRawParameterValue(p->paramID);
            if(!raw){stopSession();return;}
            parameters.push_back(p);values.push_back(raw);
        }
        active.assign(parameters.size(),false);
        history.initialise(values.size());
        before.resize(values.size());after.resize(values.size());
        observed=external.load(std::memory_order_acquire);
        session=true;
        for(auto* p:parameters)p->addListener(this);
    }
    void stopSession(){
        if(session)for(auto* p:parameters)p->removeListener(this);
        session=false;parameters.clear();values.clear();active.clear();history.clear();
        batchDepth=activeCount=0;replaying=false;before.clear();after.clear();
    }
    // May be invoked during host state restoration on any thread.
    void invalidate() noexcept {external.fetch_add(1,std::memory_order_release);}
    bool canUndo(){reconcile();return session&&!busy()&&history.canUndo();}
    bool canRedo(){reconcile();return session&&!busy()&&history.canRedo();}
    bool matches(const Snapshot& expected)const noexcept{
        if(expected.size()!=values.size())return false;
        for(std::size_t i=0;i<values.size();++i)if(snapshotValue(i)!=expected[i])return false;
        return true;
    }
    class Batch {
    public:
        explicit Batch(ParameterEditHistory& h):owner(h){owner.beginBatch();}
        ~Batch(){owner.endBatch();}
        Batch(const Batch&)=delete;Batch& operator=(const Batch&)=delete;
    private: ParameterEditHistory& owner;
    };
    Batch batch(){return Batch(*this);}
    template<class Apply> Result replay(bool redo,Apply&& apply){
        if(!session||busy()||replaying)return Result::rejected;
        reconcile();
        const auto token=external.load(std::memory_order_acquire);
        capture(after);
        const auto& current=after;
        bool exact=true;
        Result result;
        {
            juce::ScopedValueSetter<bool> guard(replaying,true);
            result=history.replay(redo,current,[&](const Snapshot& target,const Snapshot& expected){
                if(external.load(std::memory_order_acquire)!=token||!matches(expected))return false;
                const bool ok=apply(target,expected);
                exact=matches(ok?target:expected);
                return ok;
            });
        }
        if(!exact||external.load(std::memory_order_acquire)!=token){
            history.clear();observed=external.load(std::memory_order_acquire);return Result::stale;
        }
        return result;
    }
private:
    static bool messageThread() noexcept{
        auto* mm=juce::MessageManager::getInstanceWithoutCreating();
        return mm&&mm->isThisTheMessageThread();
    }
    bool busy()const noexcept{return batchDepth!=0||activeCount!=0;}
    float snapshotValue(std::size_t i)const noexcept{
        return usesRawSnapshot(*parameters[i])?values[i]->load():parameters[i]->getValue();
    }
    void capture(Snapshot& s)const noexcept{
        for(std::size_t i=0;i<values.size();++i)s[i]=snapshotValue(i);
    }
    void reconcile(){
        if(busy())return;
        const auto now=external.load(std::memory_order_acquire);
        if(now!=observed){history.clear();observed=now;}
    }
    void openTransaction(){
        reconcile();transactionToken=external.load(std::memory_order_acquire);capture(before);
    }
    void closeTransaction(){
        if(busy())return;
        capture(after);
        const auto token=external.load(std::memory_order_acquire);
        if(token==transactionToken)history.record(before,after);else history.clear();
        observed=token;
    }
    void beginBatch(){
        if(!session||replaying)return;
        if(!busy())openTransaction();
        ++batchDepth;
    }
    void endBatch(){
        if(!session||replaying||batchDepth==0)return;
        --batchDepth;closeTransaction();
    }
    void parameterValueChanged(int index,float) override{
        if(!messageThread()){invalidate();return;}
        if(replaying)return;
        if(index<0||std::size_t(index)>=active.size()||!active[std::size_t(index)])invalidate();
    }
    void parameterGestureChanged(int index,bool starting) override{
        if(!messageThread()){invalidate();return;}
        if(replaying||!session)return;
        if(index<0||std::size_t(index)>=active.size()){invalidate();return;}
        const auto i=std::size_t(index);
        if(starting){
            if(active[i]){invalidate();return;}
            if(!busy())openTransaction();
            active[i]=true;++activeCount;
        }else{
            if(!active[i]){invalidate();return;}
            active[i]=false;--activeCount;closeTransaction();
        }
    }
    std::vector<juce::RangedAudioParameter*> parameters;
    std::vector<std::atomic<float>*> values;
    std::vector<bool> active;
    ParameterTimeline<> history;
    Snapshot before,after;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> external{0};
    unsigned observed=0,transactionToken=0,batchDepth=0,activeCount=0;
    bool session=false,replaying=false;
};
}
