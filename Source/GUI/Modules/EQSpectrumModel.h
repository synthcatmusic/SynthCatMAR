#pragma once
#include "../../DSP/EQ/EQProgrammeCapture.h"
#include "DSP/Analysis/AnalysisCore.h"
#include "EQGraphModel.h"
#include "FineQSpectrumGrab.h"
namespace synthcat::gui {
struct EQSpectrumResult {
    std::uint64_t epoch=0,endSample=0,captureToken=0;double rate=0.;unsigned channels=0;
    static constexpr unsigned points=EQGraphResult::points;
    std::array<float,points> input{},output{};
    fineq::SpectrumPeaks inputPeaks,outputPeaks;
};
// FFT workspace and smoothing exclusively owned by worker. Stereo mean
// power, not a summed mono signal. Independent peak-amplitude dBFS axis.
class EQSpectrumModel {
    static constexpr unsigned n=eq::EQProgrammeFrame::size,bins=n/2+1;
    using Power=std::array<double,bins>;
public:
    bool analyse(const eq::EQProgrammeFrame& f,EQSpectrumResult& out){
        if(!std::isfinite(f.rate)||f.rate<8000.||f.rate>384000.||(f.channels!=1&&f.channels!=2)||f.endSample<n)return false;
        const bool fresh=!valid||f.epoch!=epoch||f.captureToken!=captureToken||f.rate!=rate||f.channels!=channels;
        if(!fresh&&f.endSample<=last)return false;
        if(fresh&&!fft.prepare(n,f.rate))return false;
        const double dt=fresh?0.:double(f.endSample-last)/f.rate;
        const auto smooth=[&](Power& previous,const auto& samples){Power next{};
            for(unsigned c=0;c<f.channels;++c){fft.analyse(samples[c].data(),n);const auto& db=fft.magnitudesDb();for(unsigned k=0;k<bins;++k)next[k]+=std::pow(10.,db[k]/10.)/f.channels;}
            for(unsigned k=0;k<bins;++k){const double tau=next[k]>previous[k]?.04:.15;const double decay=std::exp(-dt/tau);previous[k]=fresh?next[k]:previous[k]*decay+next[k]*(-std::expm1(-dt/tau));}
        };
        smooth(pre,f.input);smooth(post,f.output);
        EQGraphScale scale(f.rate);
        auto project=[&](const Power& p,auto& dst){for(unsigned i=0;i<dst.size();++i){const double x=double(i)/(dst.size()-1),half=.5/(dst.size()-1);const double b=scale.frequency(x)*n/f.rate;
            const unsigned lo=std::min(bins-1,static_cast<unsigned>(b)),hi=std::min(bins-1,lo+1);double peak=p[lo]+(p[hi]-p[lo])*(b-lo);
            const unsigned first=static_cast<unsigned>(std::ceil(scale.frequency(x-half)*n/f.rate)),end=std::min(bins-1,static_cast<unsigned>(std::floor(scale.frequency(x+half)*n/f.rate)));
            for(unsigned k=first;k<=end;++k)peak=std::max(peak,p[k]);
            dst[i]=static_cast<float>(10.*std::log10(std::max(1e-16,peak)));}};
        project(pre,out.input);project(post,out.output);
        out.inputPeaks=fineq::detectSpectrumPeaks(pre,f.rate);out.outputPeaks=fineq::detectSpectrumPeaks(post,f.rate);
        out.epoch=epoch=f.epoch;out.captureToken=captureToken=f.captureToken;out.endSample=last=f.endSample;out.rate=rate=f.rate;out.channels=channels=f.channels;valid=true;return true;
    }
private:
    dsp::SpectrumAnalysis fft;Power pre{},post{};bool valid=false;std::uint64_t epoch=0,last=0,captureToken=0;double rate=0.;unsigned channels=0;
};
class EQSpectrumWorker {
public:
    EQSpectrumWorker():worker([this]{run();}){}
    ~EQSpectrumWorker(){{std::lock_guard<std::mutex> l(mutex);stop=true;}wake.notify_one();worker.join();}
    void request(const eq::EQProgrammeFrame& f){{std::lock_guard<std::mutex> l(mutex);pending=f;hasPending=true;}wake.notify_one();}
    bool read(EQSpectrumResult& out){std::lock_guard<std::mutex> l(mutex);if(!hasResult)return false;out=completed;hasResult=false;return true;}
private:
    void run(){EQSpectrumModel model;for(;;){eq::EQProgrammeFrame f;{std::unique_lock<std::mutex> l(mutex);wake.wait(l,[&]{return stop||hasPending;});if(stop)return;f=pending;hasPending=false;}EQSpectrumResult r;bool ok=false;try{ok=model.analyse(f,r);}catch(...){/* discard failed preview */}if(ok){std::lock_guard<std::mutex> l(mutex);if(stop)return;completed=r;hasResult=true;}}}
    std::mutex mutex;std::condition_variable wake;bool stop=false,hasPending=false,hasResult=false;
    eq::EQProgrammeFrame pending;EQSpectrumResult completed;std::thread worker;
};
}
