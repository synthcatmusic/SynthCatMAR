#include "Source/GUI/Modules/FineQLiveDisplay.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 for(double fs:{44100.,48000.,96000.})for(unsigned ch:{1u,2u}){
    synthcat::eq::EQDisplaySnapshot s;s.sampleRate=fs;s.channels=ch;s.sampleClock=4096;s.bankRevision=7;
    auto current=[&]{return liveDisplayCurrent(s,fs,ch,true,false,true,1,7,7);};
    ck(current());ck(!liveDisplayCurrent(s,fs,ch,false,false,true,1,7,7));
    ck(!liveDisplayCurrent(s,fs,ch,true,true,true,1,7,7));ck(!liveDisplayCurrent(s,fs,ch,true,false,false,1,7,7));
    for(int status:{-1,0,2,3,4,5})ck(!liveDisplayCurrent(s,fs,ch,true,false,true,status,7,7));
    ck(!liveDisplayCurrent(s,fs,ch,true,false,true,1,8,7));ck(!liveDisplayCurrent(s,fs,ch,true,false,true,1,7,8));
    s.targetRevision=8;ck(!current());s.targetRevision=0;s.sampleClock=0;ck(!current());s.sampleClock=4096;
    s.bankRevision=0;ck(!liveDisplayCurrent(s,fs,ch,true,false,true,1,0,0));s.bankRevision=7;
    s.sampleRate=fs+1.;ck(!current());s.sampleRate=fs;s.channels=3-ch;ck(!current());s.channels=ch;ck(current());
    ck(!spectralDisplayAvailable(s));s.spectral.frames=1;s.spectral.channels=ch;s.spectral.bins=1025;ck(spectralDisplayAvailable(s));
    s.spectral.channels=3-ch;ck(!spectralDisplayAvailable(s));s.spectral.channels=ch;
    s.spectral.bins=1;ck(!spectralDisplayAvailable(s));s.spectral.bins=synthcat::eq::SpectralTelemetrySnapshot::maxBins+1;ck(!spectralDisplayAvailable(s));
 }
 std::cout<<checks<<" checks passed\n";
}
