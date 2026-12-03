#include "Source/DSP/EQ/StagedSpectralEngine.h"
#include <iostream>
#include <cstring>
#include <cstdint>
using namespace synthcat::eq;
int main(){uint64_t hash=14695981039346656037ull; auto mix=[&](double v){uint64_t bits;std::memcpy(&bits,&v,8);hash=(hash^bits)*1099511628211ull;};for(unsigned n:{1024u,2048u,4096u})for(unsigned ch:{1u,2u}){SpectralBandConfiguration cfg{};cfg[0].enabled=true;cfg[1]=cfg[0];cfg[2]=cfg[0];cfg[2].dynamics.lowHz=1000;cfg[2].dynamics.highHz=2000;cfg[2].source=KeySource::external;StagedSpectralEngine eng;if(!eng.prepare(48000,n,4,ch,cfg))return 1;std::vector<double> l(8*n),r(8*n);for(unsigned i=0;i<l.size();++i){l[i]=.1*std::sin(i*.125)+.2*std::sin(i*.281);r[i]=.2*std::cos(i*.125)+.1*std::cos(i*.31);}if(!eng.process(l.data(),ch==2?r.data():nullptr,l.size()))return 2;for(double v:l)mix(v);for(double v:r)mix(v);for(unsigned k=0;k<=n/2;++k)for(unsigned j=0;j<ch;++j)mix(eng.telemetry().attenuation(j,k));}std::cout<<std::hex<<hash<<'\n';}
