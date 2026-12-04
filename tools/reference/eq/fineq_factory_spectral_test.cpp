#include "Source/Presets/EQFactoryPresets.h"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <set>
#include <string>

using namespace synthcat::eq;
namespace {
struct Expected {unsigned preset,slot;double low,high,depth;KeySource key;};
// Zero-based catalogue indices are stable; public favourite IDs are index + 1.
constexpr Expected expected[]{
    {22,1,2200.0f,6500.0f,1.5f,KeySource::internal},
    {28,0,1800.0f,8000.0f,2.5f,KeySource::internal},
    {38,1,5500.0f,14000.0f,4.0f,KeySource::internal},
    {51,0,2300.0f,8000.0f,4.0f,KeySource::internal},
    {55,0,4800.0f,11500.0f,5.0f,KeySource::internal},
    {66,0,1500.0f,6500.0f,3.5f,KeySource::internal},
    {70,0,2200.0f,5500.0f,3.0f,KeySource::internal},
    {89,1,80.0f,280.0f,1.4f,KeySource::internal},
    {90,1,1800.0f,4100.0f,1.3f,KeySource::internal},
    {90,2,4200.0f,9000.0f,1.1f,KeySource::internal},
    {101,0,4200.0f,13000.0f,2.2f,KeySource::internal},
    {108,0,7800.0f,15000.0f,3.8f,KeySource::internal},
    {119,0,2400.0f,7500.0f,3.5f,KeySource::internal},
    {127,1,2300.0f,6800.0f,4.0f,KeySource::internal},
    {139,0,1700.0f,5700.0f,3.0f,KeySource::internal},
    {144,0,2200.0f,11500.0f,4.0f,KeySource::internal},
    {146,1,450.0f,1600.0f,2.1f,KeySource::internal},
    {146,2,2200.0f,5500.0f,2.0f,KeySource::internal},
    {169,0,35.0f,100.0f,3.0f,KeySource::internal},
    {170,0,100.0f,260.0f,3.0f,KeySource::internal},
    {171,0,220.0f,620.0f,4.0f,KeySource::internal},
    {172,0,480.0f,1000.0f,3.5f,KeySource::internal},
    {173,0,850.0f,1900.0f,4.0f,KeySource::internal},
    {174,0,1600.0f,3300.0f,3.5f,KeySource::internal},
    {175,0,3200.0f,5500.0f,4.0f,KeySource::internal},
    {176,0,5600.0f,8200.0f,5.0f,KeySource::internal},
    {177,0,9800.0f,16000.0f,3.0f,KeySource::internal},
    {178,0,150.0f,14000.0f,2.5f,KeySource::internal},
    {179,0,250.0f,750.0f,3.0f,KeySource::internal},
    {179,1,2500.0f,6000.0f,3.0f,KeySource::internal},
    {180,0,100.0f,350.0f,2.0f,KeySource::internal},
    {180,1,700.0f,2600.0f,2.0f,KeySource::internal},
    {180,2,3800.0f,12000.0f,2.0f,KeySource::internal},
    {181,1,2200.0f,7500.0f,2.0f,KeySource::internal},
    {183,0,1200.0f,6500.0f,3.0f,KeySource::pre},
    {197,0,900.0f,5200.0f,3.0f,KeySource::internal},
    {204,2,2200.0f,6500.0f,1.5f,KeySource::internal},
    {205,2,4800.0f,10500.0f,3.5f,KeySource::internal},
    {206,2,1000.0f,8000.0f,2.0f,KeySource::internal},
    {207,2,2200.0f,5600.0f,2.0f,KeySource::internal},
    {208,3,5000.0f,12000.0f,2.0f,KeySource::internal},
    {209,2,2300.0f,6500.0f,2.5f,KeySource::internal},
    {210,2,1800.0f,6500.0f,3.0f,KeySource::internal},
    {211,2,8000.0f,12500.0f,2.5f,KeySource::internal},
};
}
int main(){
    unsigned checks=0;
    auto ck=[&](bool ok){++checks;if(!ok){std::cerr<<"failed check "<<checks<<'\n';std::exit(1);}};
    const auto bank=factory::makeBank();
    ck(bank.size()==212);
    std::set<std::string> names;
    unsigned recipes=0,nodes=0,legacy=0;
    for(unsigned i=0;i<bank.size();++i){
        const auto& p=bank[i];const auto& c=p.controls.fixed;
        ck(names.insert(std::string(p.category)+"/"+std::string(p.name)).second);
        unsigned count=0;
        for(unsigned j=0;j<slotCount;++j){
            if(c.spectral[j][spEnabled]!=0.f){++legacy;ck(i==182&&j==0&&c.global[spectralEnabled]==1.f&&c.spectral[j][spLink]==0.f);}
            if(c.nodeModes[j]==0.f)continue;
            ++count;++nodes;
            const auto* row=std::find_if(std::begin(expected),std::end(expected),[&](const auto& x){return x.preset==i&&x.slot==j;});
            ck(row!=std::end(expected));
            const auto& b=c.base.bands[j];
            ck(b[enabled]==1.f&&b[shape]==float(SlotShape::bell)&&b[placement]==0.f&&b[dynamic]==0.f&&b[gain]==0.f);
            ck(std::abs(double(b[range])+row->depth)<1.e-6&&b[source]==float(row->key));
            ck(std::abs(double(b[hz])/std::sqrt(row->low*row->high)-1.)<1.e-6);
            ck(b[ratio]==4.f&&b[attack]==20.f&&b[release]==120.f);
            ck(c.spectral[j][spEnabled]==0.f&&c.global[spectralEnabled]==0.f);
            SpectralBandEnvelope env{SpectralEnvelopeShape::bell,b[hz],b[q]};
            ck(env.valid()&&std::abs(env.weight(row->low)-.5)<2.e-6&&std::abs(env.weight(row->high)-.5)<2.e-6);
        }
        if(count)++recipes;
        for(double fs:{44100.,48000.,88200.,96000.,192000.,384000.})for(unsigned width:{1u,2u}){
            SpectralNodePlan plan;
            const auto status=compileSpectralNodes(c,c.nodeModes,fs,width,plan);
            if(width==1&&p.stereoOnly){ck(status!=SpectralNodeResult::ok);continue;}
            ck(status==SpectralNodeResult::ok);
            unsigned delay=0;ck(LiveFixedLatencyEQBridge::requiredLatency(plan.config,delay)&&delay<=reservedBudgets[factoryPresetBudgetChoice]);
            if(count){
                ck(plan.config.spectralEnabled);
                std::array<bool,slotCount> lanes{};
                for(unsigned j=0;j<slotCount;++j)if(c.nodeModes[j]!=0.f){
                    const auto lane=plan.nodeLane[j];ck(lane<slotCount);ck(!lanes[lane]);lanes[lane]=true;
                    const auto& band=plan.config.spectral[lane];
                    ck(band.enabled&&band.envelope.shape==SpectralEnvelopeShape::bell&&band.dynamics.maxCutDb==-double(c.base.bands[j][range]));
                    ck(band.source==static_cast<KeySource>(unsigned(c.base.bands[j][source])));
                }
            }
        }
    }
    ck(recipes==39&&nodes==44&&legacy==1);
    ck(bank[182].name=="Unlinked stereo detail"&&bank[183].name=="Pre-chain overtone restraint");
    std::cout<<checks<<" checks PASS; "<<recipes<<" node recipes, "<<nodes<<" nodes, "<<legacy<<" legacy region\n";
}
