#pragma once
#include <atomic>
#include "../../Parameters.h"
#include "../Chain/ModuleChain.h"
#include "TransientShaperBlockCore.h"
#include "TransientShaperTelemetry.h"

namespace synthcat::dsp {
class TransientShaperModule final : public ProcessingModule {
public:
    explicit TransientShaperModule(juce::AudioProcessorValueTreeState& state) noexcept {
        namespace id=synthcat::params::id;
        attack=state.getRawParameterValue(id::transientAttack);
        sustain=state.getRawParameterValue(id::transientSustain);
        mix=state.getRawParameterValue(id::transientMix);
    }
    void prepare(double fs,int maxBlock,int channels) override {
        static_assert(ModuleChain::kMaxChunk<=dynamics::TransientShaperBlockCore::maxBlockSize);
        telemetry.invalidate();
        ready=maxBlock>0&&maxBlock<=dynamics::TransientShaperBlockCore::maxBlockSize
            &&block.prepare(fs,channels,settings(),wet());
    }
    void reset() noexcept override {
        telemetry.invalidate();
        if(ready){block.setTargets(settings());block.setMix(wet());block.reset();}
    }
    int getLatencySamples() const noexcept override {return 0;}
    void process(float* const* channels,int nc,int count) noexcept override {
        if(!ready||count<=0)return;
        block.setTargets(settings());block.setMix(wet());
        if(block.process(channels,nc,count)){const auto range=block.lastGainRange();telemetry.publish(range.minimumDb,range.maximumDb);}
        else telemetry.invalidate();
    }
    bool readHistory(dynamics::TransientShaperHistory::Snapshot& out,bool reusePrevious=false) const noexcept {return block.readHistory(out,reusePrevious);}
    bool readTelemetry(dynamics::TransientShaperTelemetry::Snapshot& out) const noexcept {return telemetry.read(out);}
private:
    static_assert(std::atomic<float>::is_always_lock_free,"APVTS values must be lock-free");
    static double read(const std::atomic<float>* p,double fallback) noexcept {
        const double x=p?p->load(std::memory_order_relaxed):fallback;
        return std::isfinite(x)?x:fallback;
    }
    dynamics::TransientSettings settings() const noexcept {return {read(attack,0.),read(sustain,0.)};}
    double wet() const noexcept {return read(mix,100.)/100.;}
    const std::atomic<float>* attack=nullptr,*sustain=nullptr,*mix=nullptr;
    dynamics::TransientShaperBlockCore block;
    dynamics::TransientShaperTelemetry telemetry;
    bool ready=false;
};
} // namespace synthcat::dsp
