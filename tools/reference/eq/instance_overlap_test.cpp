#include "Source/DSP/Analysis/InstanceSpectralOverlap.h"
#include "Source/DSP/Analysis/InstanceSpectrumPublisher.h"
#include <cstdlib>
#include <iostream>
#include <random>
#include <vector>
using R=synthcat::dsp::InstanceSpectrumRegistry;
using O=synthcat::dsp::InstanceSpectralOverlap;
using namespace std::chrono_literals;
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
R::Entry entry(R::Id id,R::Time t,float db=-160.f,double fs=48000.,unsigned n=4096){
    R::Entry e;e.id=id;e.epoch=e.sequence=1;e.captured=t;e.fresh=true;e.spectrum.sampleRate=fs;e.spectrum.fftSize=n;e.spectrum.db.fill(db);return e;
}
int main(){
    const auto now=R::Clock::now();auto a=entry(1,now),b=entry(2,now);
    auto compare=[&]{return O::compare(a,b,now);};
    auto r=compare();ck(r.status==O::Status::comparable&&r.peakScore==0.f);
    const unsigned k=72,j=100;
    a.spectrum.db[k]=-20.f;b.spectrum.db[k]=-20.f;r=compare();ck(r.points[k].score==1.f&&r.peakScore==1.f);
    b.spectrum.db[k]=-35.f;ck(std::abs(compare().points[k].score-.5f)<1.e-6f);
    b.spectrum.db[k]=-44.f;ck(compare().peakScore==0.f);
    b.spectrum.db[k]=-160.f;b.spectrum.db[j]=-20.f;ck(compare().peakScore==0.f);
    a.spectrum.db.fill(-160);b.spectrum.db.fill(-160);a.spectrum.db[k]=b.spectrum.db[k]=-67.5f;
    ck(std::abs(compare().peakScore-.5f)<1.e-6f);
    a.spectrum.db[k]=b.spectrum.db[k]=-81;ck(compare().peakScore==0.f);
    a.spectrum.db[k]=b.spectrum.db[k]=-50;a.spectrum.db[j]=0;ck(compare().peakScore==0.f);
    a=entry(1,now,-20);b=entry(2,now,-20);b.captured=now-150ms;ck(compare().status==O::Status::comparable);
    b.captured=now-151ms;ck(compare().status==O::Status::unavailable);
    a.captured=b.captured=now-500ms;ck(compare().status==O::Status::comparable);
    b.captured=now-501ms;ck(compare().status==O::Status::unavailable);
    a=entry(1,now,-20);b=entry(2,now,-20);b.captured=now+1ms;ck(compare().status==O::Status::unavailable);
    b=a;ck(compare().status==O::Status::unavailable);
    b=entry(2,now,-20);b.fresh=false;ck(compare().status==O::Status::unavailable);
    b.fresh=true;b.epoch=0;ck(compare().status==O::Status::unavailable);b.epoch=1;b.sequence=0;ck(compare().status==O::Status::unavailable);
    b.sequence=1;b.spectrum.fftSize=0;ck(compare().status==O::Status::unavailable);b.spectrum.fftSize=3000;ck(compare().status==O::Status::unavailable);
    b.spectrum.fftSize=4096;b.spectrum.db[k]=std::numeric_limits<float>::quiet_NaN();ck(compare().status==O::Status::unavailable);
    b.spectrum.db[k]=61;ck(compare().status==O::Status::unavailable);b.spectrum.db[k]=-20;b.spectrum.sampleRate=0;ck(compare().status==O::Status::unavailable);
    std::mt19937 rng(1701);
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.})for(double gs:{8000.,44100.,48000.,96000.,192000.,384000.})
    for(unsigned n:{1024u,4096u,32768u})for(unsigned m:{1024u,4096u,32768u}){
        a=entry(1,now,-20,fs,n);b=entry(2,now,-20,gs,m);
        r=compare();unsigned count=0;
        for(unsigned i=0;i<R::points;++i){const double f=R::frequency(i);const bool valid=f>=4.*std::max(fs/n,gs/m)&&f<=.5*std::min(fs,gs);count+=valid;
            ck(r.points[i].comparable==valid);ck(r.points[i].score==(valid?1.f:0.f));}
        ck(r.comparableCount==count);ck(r.peakScore==(count?1.f:0.f));
        for(unsigned i=0;i<R::points;++i){a.spectrum.db[i]=float(int(rng()%181)-160);b.spectrum.db[i]=float(int(rng()%181)-160);}
        r=compare();const auto reverse=O::compare(b,a,now);float peak=0;
        for(unsigned i=0;i<R::points;++i){const auto p=r.points[i],q=reverse.points[i];ck(p.score==q.score&&p.comparable==q.comparable);ck(std::isfinite(p.score)&&p.score>=0.f&&p.score<=1.f);if(!p.comparable)ck(p.score==0);peak=std::max(peak,p.score);}
        ck(r.peakScore==peak&&r.comparableCount==reverse.comparableCount&&r.status==reverse.status);
    }
    // Project synthetic narrowband FFT spectra onto the real shared grid.
    for(double fs:{44100.,48000.,96000.})for(unsigned n:{4096u,8192u,32768u}){
        a=entry(1,now);b=entry(2,now);std::vector<float> x(n/2+1,-160.f),y=x;
        unsigned bin=unsigned(1000.*n/fs+.5),other=unsigned(4000.*n/fs+.5);x[bin]=-12;y[bin]=-12;
        ck(synthcat::dsp::projectInstanceSpectrum(x.data(),x.data(),n,fs,a.spectrum));ck(synthcat::dsp::projectInstanceSpectrum(y.data(),y.data(),n,fs,b.spectrum));
        r=compare();ck(r.peakScore>.95f);for(unsigned i=0;i<R::points;++i)if(r.points[i].score>=O::highlightThreshold)ck(R::frequency(i)>900&&R::frequency(i)<1100);
        y[bin]=-160;y[other]=-12;ck(synthcat::dsp::projectInstanceSpectrum(y.data(),y.data(),n,fs,b.spectrum));ck(compare().peakScore==0.f);
    }
    std::cout<<checks<<" checks passed\n";
}
