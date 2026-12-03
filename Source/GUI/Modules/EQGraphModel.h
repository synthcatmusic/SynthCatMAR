#pragma once
#include "../../DSP/EQ/EQResponsePreview.h"
#include "../../DSP/EQ/FixedEQHostControls.h"
#include <condition_variable>
#include <mutex>
#include <thread>
namespace synthcat::gui {
// No audio-thread use. Graph geometry is independent of JUCE/graphics.
struct EQGraphScale {
    double topHz=20000.;
    explicit EQGraphScale(double rate=48000.) noexcept :topHz(std::isfinite(rate)?std::clamp(rate*.499,20.,30000.):20000.) {}
    double frequency(double x) const noexcept {return 10.*std::exp(std::clamp(x,0.,1.)*std::log(topHz/10.));}
    double x(double hz) const noexcept {return std::clamp(std::log(std::max(10.,hz)/10.)/std::log(topHz/10.),0.,1.);}
    static double gain(double y) noexcept{return 30.-60.*std::clamp(y,0.,1.);}
    static double y(double db) noexcept{return std::clamp((30.-db)/60.,0.,1.);}
};
// Compare inputs to the stationary graph only. Validate the entire host
// configuration separately, even when this comparison says no redraw is needed.
// A dynamic-enable change can select a different analog/minimum kernel.
inline bool sameStationaryGraph(const eq::FixedHostControls& a,const eq::FixedHostControls& b) noexcept {
    if(a.base.phase!=b.base.phase)return false;
    if(a.base.phase==2.f&&a.global[eq::linearResolution]!=b.global[eq::linearResolution])return false;
    for(unsigned i=0;i<eq::slotCount;++i)
        for(unsigned j=eq::enabled;j<=eq::dynamic;++j)
            if(a.base.bands[i][j]!=b.base.bands[i][j])return false;
    return true;
}
// Range affects only the displayed dynamic target envelope, not the base response.
inline bool sameRequestedGraph(const eq::FixedHostControls& a,const eq::FixedHostControls& b) noexcept {
    if(!sameStationaryGraph(a,b))return false;
    for(unsigned i=0;i<eq::slotCount;++i)if(a.base.bands[i][eq::enabled]!=0.f&&a.base.bands[i][eq::dynamic]!=0.f&&a.base.bands[i][eq::range]!=b.base.bands[i][eq::range])return false;
    return true;
}
// Frozen minimum-phase response of the dynamic gain filter. Applied gain is
// total gain, not the detector delta. DynamicGainFilter uses the equivalent SVF.
template<std::size_t N> bool dynamicResponse(const eq::SlotSettings& s,double fs,double totalDb,std::array<float,N>& out) noexcept {
    static_assert(N>=2);
    if(!s.enabled||static_cast<unsigned>(s.shape)>2||!std::isfinite(totalDb))return false;
    eq::Coeff c;
    if(!eq::design(fs,{static_cast<eq::Shape>(s.shape),s.hz,std::clamp(totalDb,-30.,30.),s.q,s.shelfSlope},c))return false;
    const EQGraphScale scale(fs);std::array<float,N> result{};
    for(std::size_t i=0;i<N;++i)result[i]=float(20.*std::log10(std::max(1.e-10,std::abs(eq::response(c,fs,scale.frequency(double(i)/(N-1)))))));
    out=result;return true;
}
struct EQGraphRequest {
    eq::FixedEQConfiguration config{};
    double rate=48000.;unsigned channels=2;
    std::uint64_t revision=0;
};
struct EQGraphResult {
    static constexpr unsigned points=321;
    std::uint64_t revision=0;double rate=0.;unsigned channels=0;bool valid=false;
    std::array<float,points> left{},right{};
    std::array<std::array<float,points>,eq::slotCount> bands{};
    std::array<bool,eq::slotCount> enabled{};
    std::array<bool,eq::slotCount> dynamic{};
    std::array<eq::SlotSettings,eq::slotCount> dynamicSettings{};
    std::array<std::array<float,points>,eq::slotCount> dynamicEndpoint{};
};
inline EQGraphResult buildEQGraph(const EQGraphRequest& r) noexcept {
    EQGraphResult out;out.revision=r.revision;out.rate=r.rate;out.channels=r.channels;
    eq::EQResponsePreview preview;if(!preview.prepare(r.rate,r.channels,r.config))return out;
    EQGraphScale scale(r.rate);
    const auto db=[](double mag){return static_cast<float>(20.*std::log10(std::max(1.e-10,mag)));};
    for(unsigned i=0;i<out.points;++i){const double f=scale.frequency(double(i)/(out.points-1));eq::EQResponsePreview::Matrix m;
        if(!preview.matrix(f,m))return out;
        // Output-row power response for uncorrelated unit inputs. Not a sum
        // of L/R/M/S band magnitudes; coherent stereo sources may differ.
        out.left[i]=db(std::hypot(std::abs(m[0]),std::abs(m[1])));
        out.right[i]=r.channels==2?db(std::hypot(std::abs(m[2]),std::abs(m[3]))):out.left[i];
        for(unsigned b=0;b<eq::slotCount;++b){out.enabled[b]=r.config.eq.audio.slots[b].enabled;if(!out.enabled[b])continue;eq::EQResponsePreview::Complex h;if(!preview.bandResponse(b,f,h))return out;out.bands[b][i]=db(std::abs(h));}
    }
    for(unsigned b=0;b<eq::slotCount;++b){
        const auto& slot=r.config.eq.audio.slots[b];const auto& d=r.config.eq.dynamics[b];
        if(!slot.enabled||!d.enabled)continue;
        if(!dynamicResponse(slot,r.rate,slot.gainDb+d.detector.rangeDb,out.dynamicEndpoint[b]))return out;
        out.dynamic[b]=true;out.dynamicSettings[b]=slot;
    }
    out.valid=true;return out;
}
// Latest-wins, one outstanding request and one result. UI copies POD data;
// expensive FIR design/curve calculations never execute on UI or audio.
class EQGraphWorker {
public:
    EQGraphWorker():worker([this]{run();}){}
    ~EQGraphWorker(){ {std::lock_guard<std::mutex> l(mutex);stop=true;} wake.notify_one();worker.join(); }
    void request(const EQGraphRequest& r){ {std::lock_guard<std::mutex> l(mutex);pending=r;hasPending=true;}wake.notify_one(); }
    bool read(EQGraphResult& result){std::lock_guard<std::mutex> l(mutex);if(!hasResult)return false;result=completed;hasResult=false;return true;}
private:
    void run(){for(;;){EQGraphRequest r;{std::unique_lock<std::mutex> l(mutex);wake.wait(l,[&]{return stop||hasPending;});if(stop)return;r=pending;hasPending=false;}auto v=buildEQGraph(r);{std::lock_guard<std::mutex> l(mutex);if(stop)return;completed=std::move(v);hasResult=true;}}}
    std::mutex mutex;std::condition_variable wake;bool stop=false,hasPending=false,hasResult=false;
    EQGraphRequest pending;EQGraphResult completed;std::thread worker;
};
}
