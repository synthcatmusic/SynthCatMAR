#include "Source/Presets/EQFactoryPresets.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::eq;
int main(){
 unsigned checks=0;auto ck=[&](bool ok){++checks;if(!ok){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 const auto bank=factory::makeBank();ck(bank.size()==212);
 unsigned recipes=0,bands=0,boosts=0,automatic=0,timing=0,rmsCount=0,hybrids=0;
 for(const auto& p:bank){
    const auto& c=p.controls.fixed;unsigned dyn=0,spectral=0,stat=0;
    FixedEQConfiguration cfg;ck(decodeUnifiedHostControls(c,48000.,2,cfg));
    for(unsigned i=0;i<slotCount;++i){
        const auto& b=c.base.bands[i];if(!b[enabled])continue;
        if(c.nodeModes[i]){++spectral;ck(!b[dynamic]&&!b[autoThreshold]&&!b[autoTiming]);continue;}
        if(!b[dynamic]){++stat;continue;}
        ++dyn;++bands;boosts+=b[range]>0;automatic+=b[autoThreshold]!=0;timing+=b[autoTiming]!=0;rmsCount+=b[detector]!=0;
        const auto& d=cfg.eq.dynamics[i];ck(d.enabled&&d.detector.rangeDb==b[range]);
        ck(d.adaptive.autoThreshold==(b[autoThreshold]!=0)&&d.adaptive.autoTiming==(b[autoTiming]!=0));
        ck(d.detector.mode==static_cast<DynamicDetectorMode>(unsigned(b[detector])));
        ck(d.source==static_cast<KeySource>(unsigned(b[source])));
        for(double fs:{44100.,48000.,96000.}){
            AdaptiveDynamics a;ck(a.prepare(fs,d.detector,d.adaptive));
            // Synthetic detector-domain levels, not a listening test.
            const double quiet=d.adaptive.autoThreshold?-42.:d.detector.thresholdDb-12.;
            for(unsigned k=0;k<unsigned(fs*.2/d.detector.controlFrames);++k)ck(std::abs(a.target(quiet))<1.e-9);
            if(d.adaptive.autoThreshold){ck(a.reading().learned);ck(std::abs(a.reading().thresholdDb-(quiet+6.))<1.e-6);}
            const double loud=d.adaptive.autoThreshold?quiet+30.:d.detector.thresholdDb+30.;
            const double target=a.target(loud);ck(std::abs(target)>0.&&std::abs(target)<=std::abs(d.detector.rangeDb));ck(target*d.detector.rangeDb>0.);
            ck(a.smoothingRate(target,0.)>0.&&a.smoothingRate(0.,target)>0.);
        }
    }
    recipes+=dyn!=0;
    if(p.category=="Hybrid EQ"){
        ++hybrids;ck(dyn>0&&spectral>0&&stat>0);ck(!p.stereoOnly&&c.base.phase==0.f);
        ck(!c.global[spectralEnabled]);ck(cfg.spectralEnabled);
    }else ck(!(dyn&&spectral));
 }
 ck(recipes==64&&bands==73&&boosts==2&&hybrids==8);
 ck(automatic==16&&timing==3&&rmsCount==11);
 std::cout<<checks<<" checks PASS; "<<recipes<<" dynamic recipes, "<<bands<<" bands, "<<hybrids<<" hybrids\n";
}
