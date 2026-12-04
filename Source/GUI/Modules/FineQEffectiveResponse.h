#pragma once
#include "EQGraphModel.h"
#include "../../DSP/EQ/EQDisplayTelemetry.h"
namespace synthcat::gui::fineq {
// Frozen row-power estimate for uncorrelated unit inputs. The spectral stage
// is after the entire EQ matrix, so each output row has its own attenuation.
// This is not a measurement, a crossfade response or a time-varying transfer.
struct EffectiveRequest {
    eq::FixedEQConfiguration config{};
    eq::EQDisplaySnapshot snapshot{};
    std::array<float,EQGraphResult::points> left{},right{};
    std::uint64_t generation=0;
};
struct EffectivePoint {double x=0.;float left=0.f,right=0.f;};
struct EffectiveResult {
    static constexpr unsigned capacity=EQGraphResult::points+eq::SpectralTelemetrySnapshot::maxBins;
    std::array<EffectivePoint,capacity> points{};
    unsigned count=0,channels=0;
    std::uint64_t generation=0,bankRevision=0,sampleClock=0;
    bool valid=false;
};
inline EffectiveResult buildEffectiveResponse(const EffectiveRequest& r) noexcept {
    EffectiveResult out;const auto& s=r.snapshot;auto c=r.config;
    out.generation=r.generation;out.bankRevision=s.bankRevision;out.sampleClock=s.sampleClock;out.channels=s.channels;
    if(!s.sampleClock||!s.bankRevision||s.targetRevision||s.mode!=c.mode||
       !std::isfinite(s.sampleRate)||s.sampleRate<8000.||s.sampleRate>384000.||(s.channels!=1&&s.channels!=2))return out;
    auto left=r.left,right=r.right;bool dynamic=false;
    for(unsigned i=0;i<eq::slotCount;++i){auto& slot=c.eq.audio.slots[i];const bool enabled=slot.enabled&&c.eq.dynamics[i].enabled;
        if(enabled!=s.dynamic[i].active)return out;
        if(enabled){const double gain=s.dynamic[i].appliedDb;if(!std::isfinite(gain)||gain< -30.||gain>30.)return out;slot.gainDb=gain;dynamic=true;}
    }
    const auto& sp=s.spectral;const bool spectral=c.spectralEnabled;
    if(spectral){if(!sp.frames||sp.channels!=s.channels||sp.bins<2||sp.bins>sp.maxBins||sp.bins!=c.fft/2+1)return out;
        for(unsigned ch=0;ch<sp.channels;++ch)for(unsigned k=0;k<sp.bins;++k)if(!std::isfinite(sp.attenuation[ch][k])||sp.attenuation[ch][k]<0.f)return out;
    }else if(sp.bins||sp.frames)return out;
    if(!dynamic&&!spectral)return out;
    const EQGraphScale scale(s.sampleRate);
    if(dynamic){eq::EQResponsePreview preview;if(!preview.prepare(s.sampleRate,s.channels,c))return out;
        const auto db=[](double mag){return float(20.*std::log10(std::max(1.e-10,mag)));};
        for(unsigned i=0;i<left.size();++i){eq::EQResponsePreview::Matrix m;
            if(!preview.matrix(scale.frequency(double(i)/(left.size()-1)),m))return out;
            left[i]=db(std::hypot(std::abs(m[0]),std::abs(m[1])));right[i]=s.channels==2?db(std::hypot(std::abs(m[2]),std::abs(m[3]))):left[i];
        }
    }
    for(unsigned i=0;i<left.size();++i)if(!std::isfinite(left[i])||!std::isfinite(right[i]))return out;
    const double binHz=spectral?s.sampleRate/(2.*(sp.bins-1)):0.;
    const auto interpolate=[](const auto& a,unsigned n,double index){index=std::clamp(index,0.,double(n-1));const auto i=std::min(n-2,static_cast<unsigned>(index));return double(a[i])+(index-i)*(double(a[i+1])-a[i]);};
    const auto emit=[&](double x,double hz){const auto index=x*(left.size()-1);const double l=interpolate(left,unsigned(left.size()),index),rr=interpolate(right,unsigned(right.size()),index);
        const double cutL=spectral?interpolate(sp.attenuation[0],sp.bins,hz/binHz):0.;
        const double cutR=spectral&&s.channels==2?interpolate(sp.attenuation[1],sp.bins,hz/binHz):cutL;
        out.points[out.count++]={x,float(l-cutL),float((s.channels==2?rr:l)-cutR)};
    };
    // Merge the parametric grid with every FFT bin inside the plot. Preserve
    // low-frequency parametric resolution and narrow high-frequency cuts.
    unsigned k=1;for(unsigned i=0;i<left.size();++i){const double x=double(i)/(left.size()-1),hz=scale.frequency(x);
        if(spectral){while(k<sp.bins&&k*binHz<=10.)++k;while(k<sp.bins&&k*binHz<hz){const double f=k++*binHz;emit(scale.x(f),f);}if(k<sp.bins&&k*binHz==hz)++k;}
        emit(x,hz);
    }
    out.valid=true;return out;
}
class EffectiveWorker {
public:
    EffectiveWorker():worker([this]{run();}){}
    ~EffectiveWorker(){{std::lock_guard<std::mutex> l(mutex);stop=true;}wake.notify_one();worker.join();}
    void request(const EffectiveRequest& r){{std::lock_guard<std::mutex> l(mutex);pending=r;hasPending=true;}wake.notify_one();}
    bool read(EffectiveResult& out){std::lock_guard<std::mutex> l(mutex);if(!hasResult)return false;out=completed;hasResult=false;return true;}
private:
    void run(){for(;;){EffectiveRequest r;{std::unique_lock<std::mutex> l(mutex);wake.wait(l,[&]{return stop||hasPending;});if(stop)return;r=pending;hasPending=false;}auto v=buildEffectiveResponse(r);{std::lock_guard<std::mutex> l(mutex);if(stop)return;completed=std::move(v);hasResult=true;}}}
    std::mutex mutex;std::condition_variable wake;bool stop=false,hasPending=false,hasResult=false;
    EffectiveRequest pending;EffectiveResult completed;std::thread worker;
};
}
