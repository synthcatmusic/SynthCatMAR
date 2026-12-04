#include "Parameters.h"
#include <iostream>
#include <set>
#include <cstdlib>
struct Probe final:juce::AudioProcessor {
    juce::AudioProcessorValueTreeState state;
    Probe(bool mb,bool cuts,bool select,unsigned eq):state(*this,nullptr,"MAR",synthcat::params::createLayout(mb,cuts,select,eq==1,eq==2,eq==3,2)){}
    const juce::String getName()const override{return "MAR parameter probe";}
    void prepareToPlay(double,int)override{} void releaseResources()override{} void processBlock(juce::AudioBuffer<float>&,juce::MidiBuffer&)override{}
    double getTailLengthSeconds()const override{return 0;} bool acceptsMidi()const override{return false;} bool producesMidi()const override{return false;}
    juce::AudioProcessorEditor* createEditor()override{return nullptr;} bool hasEditor()const override{return false;}
    int getNumPrograms()override{return 1;} int getCurrentProgram()override{return 0;} void setCurrentProgram(int)override{} const juce::String getProgramName(int)override{return {};}
    void changeProgramName(int,const juce::String&)override{} void getStateInformation(juce::MemoryBlock&)override{} void setStateInformation(const void*,int)override{}
};
int main(){juce::ScopedJuceInitialiser_GUI init;unsigned checks=0;auto ck=[&](bool ok){++checks;if(!ok){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};int base[]{36,76,74,78},extra[]{0,482,823,848};
for(unsigned m=0;m<4;++m){Probe orig(m!=0,m==1,m==3,0);for(unsigned v=0;v<4;++v){Probe p(m!=0,m==1,m==3,v);auto& params=p.getParameters();ck(params.size()==base[m]+extra[v]);int live=0;std::set<juce::String> ids;std::set<unsigned> hashes;for(int i=0;i<params.size();++i){auto* a=dynamic_cast<juce::RangedAudioParameter*>(params[i]);ck(a!=nullptr);ck(ids.insert(a->paramID).second);auto h=unsigned(a->paramID.hashCode())&0x7fffffffu;ck(hashes.insert(h).second);ck(h!=0x70727374u&&h!=0x62797073u);bool expected=i<base[m]?a->paramID!="multiband_latency_policy":a->paramID=="eq_bypass"||(v==3&&a->paramID!="eq_latency_budget");if(expected!=a->isAutomatable())std::cerr<<a->paramID<<'\n';ck(expected==a->isAutomatable());live+=a->isAutomatable();if(i<base[m]){auto* b=dynamic_cast<juce::RangedAudioParameter*>(orig.getParameters()[i]);ck(b&&a->paramID==b->paramID&&a->getVersionHint()==b->getVersionHint()&&a->getDefaultValue()==b->getDefaultValue());}}std::cout<<m<<'/'<<v<<": "<<live<<'/'<<params.size()<<" automatable\n";if(m==3&&v==3)ck(live==924);}}
std::cout<<checks<<" checks passed\n";}
