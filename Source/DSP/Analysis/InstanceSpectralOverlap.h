#pragma once
#include "InstanceSpectrumRegistry.h"
#include <algorithm>

namespace synthcat::dsp {
// Visual diagnostic only: a common peak-spectrum activity indicator, not
// masking, band loudness, coherence, phase cancellation or an EQ prescription.
// Consumer/message thread; no registry access or parameter/audio writes.
class InstanceSpectralOverlap final {
    using R=InstanceSpectrumRegistry;
public:
    enum class Status { unavailable, comparable, noCommonResolution };
    struct Point {float score=0.f;bool comparable=false;};
    struct Result {
        Status status=Status::unavailable;
        std::array<Point,R::points> points{};
        unsigned comparableCount=0;
        float peakScore=0.f;
    };
    static constexpr auto maxPublicationSkew=std::chrono::milliseconds(150);
    static constexpr float highlightThreshold=.5f;
    // Equal physical-Hz coordinates, but do not infer narrowband structure
    // below four bins of the coarser FFT. This is a conservative heuristic.
    static Result compare(const R::Entry& a,const R::Entry& b,R::Time now) noexcept {
        Result out;
        if(!a.id||!b.id||a.id==b.id||!usable(a,now)||!usable(b,now))return out;
        const auto older=std::min(a.captured,b.captured),newer=std::max(a.captured,b.captured);
        if(newer-older>maxPublicationSkew)return out;
        const auto& x=a.spectrum;const auto& y=b.spectrum;
        const double lower=4.*std::max(x.sampleRate/x.fftSize,y.sampleRate/y.fftSize);
        const double upper=.5*std::min(x.sampleRate,y.sampleRate);
        float peakX=-160.f,peakY=-160.f;
        for(unsigned i=0;i<R::points;++i){
            const double hz=R::frequency(i);
            if(hz<lower||hz>upper)continue;
            out.points[i].comparable=true;++out.comparableCount;
            peakX=std::max(peakX,x.db[i]);peakY=std::max(peakY,y.db[i]);
        }
        if(!out.comparableCount){out.status=Status::noCommonResolution;return out;}
        out.status=Status::comparable;
        for(unsigned i=0;i<R::points;++i)if(out.points[i].comparable){
            const float dx=x.db[i],dy=y.db[i];
            const float ax=std::min(ramp(dx,-80.f,-55.f),ramp(dx-peakX,-36.f,-12.f));
            const float ay=std::min(ramp(dy,-80.f,-55.f),ramp(dy-peakY,-36.f,-12.f));
            const float balance=1.f-ramp(std::abs(dx-dy),6.f,24.f);
            auto& score=out.points[i].score;score=std::min(ax,ay)*balance;
            out.peakScore=std::max(out.peakScore,score);
        }
        return out;
    }
private:
    static float ramp(float x,float low,float high) noexcept {
        return std::clamp((x-low)/(high-low),0.f,1.f);
    }
    static bool usable(const R::Entry& e,R::Time now) noexcept {
        const auto& s=e.spectrum;const auto n=s.fftSize;
        if(!e.fresh||!e.epoch||!e.sequence||e.captured>now||e.captured<now-R::freshness||
           !std::isfinite(s.sampleRate)||s.sampleRate<8000.||s.sampleRate>384000.||
           n<1024||n>32768||(n&(n-1)))return false;
        for(float db:s.db)if(!std::isfinite(db)||db< -160.f||db>60.f)return false;
        return true;
    }
};
} // namespace synthcat::dsp
