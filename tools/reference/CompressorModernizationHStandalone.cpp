#include "Source/DSP/Dynamics/CompressorPresets.h"
#include "Source/GUI/Modules/CompressorPreviewCache.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>
using namespace synthcat::dynamics;
using namespace synthcat::gui;
namespace {
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
}
int main(){
    const std::array<float,7> lo{-80,1,0,.01f,1,0,0},hi{0,40,24,1000,5000,100,1};
    const std::array<std::array<float,7>,6> original{{
        {-12,1.5f,6,30,150,100,1},{-18,2,6,30,100,100,1},{-20,1.5f,12,50,200,100,1},
        {-18,4,3,25,80,100,0},{-10,4,2,1,60,100,0},{-24,8,3,5,100,35,0}}};
    const std::array<std::string_view,6> originalNames{"Transparent Master","Mastering Glue","Gentle Dynamics","Punch","Peak Control","Parallel Compression"};
    ck(!compressorPresetForId(0)&&!compressorPresetForId(-1)&&!compressorPresetForId(22)&&!compressorPresetForId(100));
    for(int id=1;id<=21;++id){
        const auto& p=*compressorPresetForId(id);
        ck(p.style==(id<=6?-1:(id-7)/3));
        if(id<=6){ck(p.values==original[std::size_t(id-1)]);ck(p.name==originalNames[std::size_t(id-1)]);}
        for(int style=0;style<5;++style)ck(matchCompressorPreset(p.values,style)==(p.style<0||style==p.style?id:0));
        for(std::size_t j=0;j<p.values.size();++j){
            ck(std::isfinite(p.values[j])&&p.values[j]>=lo[j]&&p.values[j]<=hi[j]);
            auto v=p.values;v[j]=std::numeric_limits<float>::quiet_NaN();ck(matchCompressorPreset(v,p.style)==0);
        }
        for(int other=id+1;other<=21;++other)ck(p.values!=compressorPresetForId(other)->values&&std::string_view(p.name)!=compressorPresetForId(other)->name);
        auto custom=p.values;custom[0]-=.2f;ck(matchCompressorPreset(custom,p.style)==0);
        CompressorTransferModel model;CompressorCurveSamples cache;
        for(double makeup:{-24.,0.,6.,24.})for(double mix:{0.,.35,.5,1.}){
            model.configure({p.values[0],p.values[1],p.values[2],p.values[3],p.values[4],0.,compressorStyleFromChoice(p.style)},makeup,mix);
            auto revision=cache.revision();cache.update(model);ck(cache.revision()==revision+1);
            for(int i=0;i<cache.count;++i){auto expected=model.at(cache.input(i)),actual=cache.at(i);ck(actual.wetDb==expected.wetDb&&actual.mixedDb==expected.mixedDb);}
            for(int repeat=0;repeat<3;++repeat)ck(cache.revision()==revision+1);
        }
    }
    constexpr double pi=3.14159265358979323846;
    CompressorSidechainPreview sc;
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.})for(bool hp:{false,true})for(bool lp:{false,true})for(double h:{10.,80.,1000.,20000.})for(double l:{10.,1000.,12000.,20000.}){
        sc.update(fs,hp,lp,h,l);const auto revision=sc.revision();
        for(int i=0;i<sc.count;++i){
            double f=10.*std::pow(std::min(20000.,fs*.45)/10.,double(i)/(sc.count-1));
            double w=std::tan(pi*f/fs),a=std::tan(pi*std::clamp(h,10.,fs*.45)/fs),b=std::tan(pi*std::clamp(l,10.,fs*.45)/fs);
            const double gh=hp?1./std::sqrt(1.+std::pow(a/w,4.)):1.,gl=lp?1./std::sqrt(1.+std::pow(w/b,4.)):1.;
            const float ref=float(std::clamp(-20.*std::log10(gh*gl)/48.,0.,1.));
            ck(std::abs(sc.at(i)-ref)<1.e-6f);
        }
        ck(!sc.update(fs,hp,lp,h,l)&&sc.revision()==revision);
        if(!hp)ck(!sc.update(fs,hp,lp,1234.,l));
        if(!lp)ck(!sc.update(fs,hp,lp,h,9876.));
    }
    sc.update(std::numeric_limits<double>::quiet_NaN(),true,true,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN());
    ck(!sc.update(48000.,true,true,80.,12000.));
    std::cout<<checks<<" checks passed\n";
}
