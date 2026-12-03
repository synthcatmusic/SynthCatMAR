#include "Source/DSP/EQ/FixedEQHostControls.h"
#include <cassert>
#include <iostream>
using namespace synthcat::eq;
int main(){unsigned checks=0; auto test=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.})for(unsigned ch:{1u,2u})for(int mode=0;mode<3;++mode)for(int r=0;r<3;++r)for(int p=0;p<3;++p)for(int n=0;n<4;++n)for(int o=0;o<3;++o){
 FixedHostControls in;in.base.phase=float(mode);in.global[linearResolution]=float(r);in.global[linearPartition]=float(p);in.global[spectralEnabled]=1;in.global[spectralFFT]=float(n);in.global[spectralOverlap]=float(o);auto& b=in.spectral[3];b[spEnabled]=1;b[spSource]=2;b[spLow]=200;b[spHigh]=8000;b[spLink]=37.5f;
 FixedEQConfiguration out;test(decodeFixedHostControls(in,fs,ch,out));test(static_cast<int>(out.mode)==mode);test(static_cast<int>(out.resolution)==r);test(out.partition==(128u<<p));test(out.fft==(1024u<<n));test(out.overlap==(2u<<o));test(out.spectralEnabled);test(out.spectral[3].enabled&&out.spectral[3].source==KeySource::external);test(out.spectral[3].dynamics.highHz==std::min(8000.,fs/2));test(out.spectral[3].dynamics.link==.375);test(!out.spectral[2].enabled);
}
 FixedHostControls in;FixedEQConfiguration out;out.partition=512;in.global[spectralFFT]=1.5f;test(!decodeFixedHostControls(in,48000,2,out)&&out.partition==512);
 in=FixedHostControls{};in.spectral[0][spGuard]=12;test(!decodeFixedHostControls(in,48000,2,out));in=FixedHostControls{};in.spectral[0][spLow]=9000;test(!decodeFixedHostControls(in,48000,2,out));
 in=FixedHostControls{};in.spectral[0][spEnabled]=1;in.spectral[0][spLow]=5000;test(decodeFixedHostControls(in,8000,2,out)&&!out.spectral[0].enabled);
 in=FixedHostControls{};in.base.phase=2;in.base.bands[0][enabled]=1;in.base.bands[0][dynamic]=1;test(!decodeFixedHostControls(in,48000,2,out));in.base.bands[0][dynamic]=0;in.base.bands[0][shape]=9;test(!decodeFixedHostControls(in,48000,2,out));
 in=FixedHostControls{};in.base.phase=std::numeric_limits<float>::quiet_NaN();test(!decodeFixedHostControls(in,48000,2,out));
 std::cout<<checks<<" checks, 0 failures\n";
}
