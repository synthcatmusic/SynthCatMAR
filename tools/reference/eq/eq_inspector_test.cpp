#include "Source/GUI/Modules/EQInspectorModel.h"
#include <iostream>
#include <limits>
#include <cstdlib>
using namespace synthcat;
using namespace synthcat::gui;
using S=EQEditScope;
unsigned checks=0;
void check(bool ok){++checks;if(!ok){std::cerr<<"Failure at check "<<checks<<'\n';std::exit(1);}}
int main(){eq::FixedHostControls c;float out=0;
    for(unsigned b=0;b<eq::slotCount;++b)for(unsigned r=0;r<eq::slotCount;++r){
        for(unsigned shape=0;shape<10;++shape)for(unsigned phase=0;phase<3;++phase){c.base.bands[b][eq::shape]=static_cast<float>(shape);c.base.phase=static_cast<float>(phase);
            check(inspectorValue(c,{S::band,eq::dynamic},b,r,2,1,out)==(shape<=2&&phase!=2));
            check(inspectorValue(c,{S::band,eq::dynamic},b,r,2,0,out)&&out==0);
            for(float o:{1.f,1.5f,3.5f,7.f,15.5f,16.f}){check(inspectorValue(c,{S::band,eq::order},b,r,2,o,out));if(shape==5||shape==6)check(out>=2&&std::fmod(out,2.f)==0);else if(shape==9)check(std::floor(out)==out);else check(out==o);}
        }
        for(unsigned ch:{1u,2u})for(unsigned p=0;p<5;++p)check(inspectorValue(c,{S::band,eq::placement},b,r,ch,static_cast<float>(p),out)==(ch==2||p<2));
        c.spectral[r][eq::spHigh]=4000;c.spectral[r][eq::spLow]=300;c.spectral[r][eq::spRadius]=8;c.spectral[r][eq::spGuard]=4;
        check(inspectorValue(c,{S::spectral,eq::spLow},b,r,2,8000,out)&&out==4000);
        check(inspectorValue(c,{S::spectral,eq::spHigh},b,r,2,1,out)&&out==300);
        check(inspectorValue(c,{S::spectral,eq::spGuard},b,r,2,20,out)&&out==7);
        check(inspectorValue(c,{S::spectral,eq::spRadius},b,r,2,2,out)&&out==5);
        check(c.spectral[r][eq::spLow]==300&&c.spectral[r][eq::spHigh]==4000&&c.spectral[r][eq::spGuard]==4&&c.spectral[r][eq::spRadius]==8);
        for(unsigned i=0;i<eq::spFieldCount;++i){const auto& spec=eq::spFields[i];check(inspectorValue(c,{S::spectral,i},b,r,2,spec.initial,out)&&eq::fieldValid(out,spec));}
        for(unsigned i=0;i<eq::fixedFieldCount;++i){const auto& spec=eq::fixedFields[i];check(inspectorValue(c,{S::engine,i},b,r,2,spec.initial,out)&&out==spec.initial);}
    }
    check(!inspectorValue(c,{S::band,eq::gain},24,0,2,0,out));check(!inspectorValue(c,{S::band,eq::gain},0,24,2,0,out));check(!inspectorValue(c,{S::band,eq::gain},0,0,3,0,out));check(!inspectorValue(c,{S::band,eq::fieldCount},0,0,2,0,out));check(!inspectorValue(c,{S::spectral,eq::spRatio},0,0,2,std::numeric_limits<float>::quiet_NaN(),out));
    // All supported edit policies produce settings accepted by the real decoder.
    for(unsigned shape=0;shape<10;++shape)for(unsigned ch:{1u,2u}){eq::FixedHostControls d;auto& b=d.base.bands[23];b[eq::shape]=static_cast<float>(shape);b[eq::enabled]=1;
       for(float o:{1.f,2.5f,3.f,15.5f,16.f}){check(inspectorValue(d,{S::band,eq::order},23,0,ch,o,out));b[eq::order]=out;eq::FixedEQConfiguration decoded;check(eq::decodeFixedHostControls(d,48000,ch,decoded));}
    }
    std::cout<<checks<<" checks passed\n";
}
