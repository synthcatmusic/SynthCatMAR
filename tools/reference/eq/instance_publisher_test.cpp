#include "Source/DSP/Analysis/InstanceSpectrumPublisher.h"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace synthcat::dsp;
using R=InstanceSpectrumRegistry;
unsigned checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
int main(){
    R registry;InstanceSpectrumPublisher a(registry),b(registry);
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.})for(unsigned n:{1024u,4096u,32768u}){
        std::vector<float> l(n/2+1,-6.f),r(n/2+1,-12.f);R::Spectrum s;
        ck(projectInstanceSpectrum(l.data(),r.data(),n,fs,s));ck(s.sampleRate==fs&&s.fftSize==n);
        const auto expected=10.*std::log10((std::pow(10.,-.6)+std::pow(10.,-1.2))*.5);
        for(unsigned i=0;i<R::points;++i)ck(std::abs(s.db[i]-(R::frequency(i)>fs/2?-160.:expected))<1.e-5);
        l.assign(n/2+1,-160.f);r=l;const unsigned bin=unsigned(1000.*n/fs+.5);l[bin]=r[bin]=-3.f;
        ck(projectInstanceSpectrum(l.data(),r.data(),n,fs,s));
        // The peak is retained within its nearest log cell, except when the
        // chosen low FFT resolution places it outside the 20 Hz–20 kHz grid.
        ck(*std::max_element(s.db.begin(),s.db.end())>-6.f);
    }
    std::vector<float> x(513,-20.f);R::Spectrum invalid;
    ck(!projectInstanceSpectrum(x.data(),x.data(),1000,48000.,invalid));
    ck(!projectInstanceSpectrum(nullptr,x.data(),1024,48000.,invalid));
    a.service();ck(!a.identity()&&registry.read().count==0);
    a.requestSharing(true);b.requestSharing(true);
    auto ta=a.tagForBlock(false);b.tagForBlock(false);a.service();b.service();
    ck(a.identity()!=0&&b.identity()!=0&&a.identity()!=b.identity());ck(a.peers().count==1);
    for(unsigned i=0;i<1023;++i)a.observe(ta,i);
    ck(!a.frame(x.data(),x.data(),1024,48000,1023,R::Clock::now()));
    a.observe(ta,1023);ck(a.frame(x.data(),x.data(),1024,48000,1024,R::Clock::now()));
    ck(b.peers().entries[0].fresh&&b.peers().entries[0].spectrum.fftSize==1024);
    ck(!a.frame(x.data(),x.data(),1024,48000,1024,R::Clock::now()));
    auto off=a.tagForBlock(true);a.service();ck(!b.peers().entries[0].fresh);
    for(unsigned i=1024;i<2048;++i)a.observe(off,i);
    ck(!a.frame(x.data(),x.data(),1024,48000,2048,R::Clock::now()));
    auto fresh=a.tagForBlock(false);a.service();ck(fresh!=ta);
    for(unsigned i=2048;i<3072;++i)a.observe(ta,i);
    ck(!a.frame(x.data(),x.data(),1024,48000,3072,R::Clock::now()));
    for(unsigned i=3072;i<4096;++i)a.observe(fresh,i);
    ck(a.frame(x.data(),x.data(),1024,48000,4096,R::Clock::now()));
    a.gap();ck(!b.peers().entries[0].fresh);a.observe(fresh,5000);
    ck(!a.frame(x.data(),x.data(),1024,48000,5001,R::Clock::now()));
    a.requestSharing(false);a.service();ck(b.peers().count==0&&a.identity()==0);
    a.requestSharing(true);ta=a.tagForBlock(false);a.service();ck(a.identity()!=0);a.reset();b.reset();ck(registry.read().count==0);
    std::cout<<checks<<" checks passed\n";
}
