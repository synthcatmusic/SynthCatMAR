#include "EQHostParameters.h"
#include "AutomaticEQHostControls.h"
namespace synthcat::eq {
juce::String bandParameterId(unsigned i,unsigned f){return "eq_band_"+juce::String(static_cast<int>(i+1)).paddedLeft('0',2)+"_"+hostFields[f].id;}
// Automatic variant exposes live requests, including topology changes.
// Worker coalesces them; invalid or over-budget configurations are rejected.
// The stopped-prepare latency budget and older preview variants remain restricted.
juce::String spectralParameterId(unsigned i,unsigned f){return "eq_spectral_band_"+juce::String(static_cast<int>(i+1)).paddedLeft('0',2)+"_"+spFields[f].id;}
juce::String spectralNodeModeId(unsigned i){return "eq_band_"+juce::String(static_cast<int>(i+1)).paddedLeft('0',2)+"_spectral_mode";}
void appendHostParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout,bool fixedTopology,bool automatic,int defaultBudgetChoice){
    fixedTopology=fixedTopology||automatic;
    using namespace juce;
    constexpr int version=9;
    layout.add(std::make_unique<AudioParameterBool>(ParameterID{hostBypassId,version},"EQ Bypass",true));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{hostPhaseId,version},"EQ Phase",(fixedTopology?StringArray{"Minimum","Analog (experimental)","Linear"}:StringArray{"Minimum","Analog (experimental)"}),0,AudioParameterChoiceAttributes().withAutomatable(automatic)));
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<fieldCount;++j){const auto& f=hostFields[j];
        const auto id=ParameterID{bandParameterId(i,j),version};const auto name="EQ "+String(static_cast<int>(i+1))+" "+f.name;
        if(j==enabled||j==dynamic||j==autoThreshold||j==autoTiming){layout.add(std::make_unique<AudioParameterBool>(id,name,f.initial!=0,AudioParameterBoolAttributes().withAutomatable(automatic)));continue;}
        StringArray choices;
        if(j==shape)choices=StringArray{"Bell","Low Shelf","High Shelf","Low Cut","High Cut","Notch","Band Pass","Tilt Shelf","Flat Tilt","All Pass"};
        if(j==placement)choices=StringArray{"Stereo","Left","Right","Mid","Side"};
        if(j==source)choices=StringArray{"Internal","Pre","External"};
        if(j==detector)choices=StringArray{"Peak","RMS"};
        if(!choices.isEmpty()){layout.add(std::make_unique<AudioParameterChoice>(id,name,choices,static_cast<int>(f.initial),AudioParameterChoiceAttributes().withAutomatable(automatic)));continue;}
        NormalisableRange<float> r(f.lo,f.hi,f.step);
        if(j==hz||j==q||j==attack||j==release||j==rms)r.setSkewForCentre(f.initial);
        auto attrs=AudioParameterFloatAttributes().withLabel(j==ratio?"":f.unit).withAutomatable(automatic);
        if(j==ratio)attrs=attrs.withStringFromValueFunction([](float v,int){return String(v,1)+":1";}).withValueFromStringFunction([](const String& s){return s.upToFirstOccurrenceOf(":",false,false).getFloatValue();});
        layout.add(std::make_unique<AudioParameterFloat>(id,name,r,f.initial,attrs));
    }
    if(!fixedTopology)return;
    constexpr int fixedVersion=10;
    for(unsigned j=0;j<fixedFieldCount;++j){const auto& f=fixedFields[j];const ParameterID id{f.id,fixedVersion};
        if(j==spectralEnabled){layout.add(std::make_unique<AudioParameterBool>(id,f.name,false,AudioParameterBoolAttributes().withAutomatable(automatic)));continue;}
        StringArray choices;
        if(j==linearResolution)choices={"Low","Medium","High"};
        if(j==linearPartition)choices={"128","256","512"};
        if(j==spectralFFT)choices={"1024","2048","4096","8192"};
        if(j==spectralOverlap)choices={"50%","75%","87.5%"};
        layout.add(std::make_unique<AudioParameterChoice>(id,f.name,choices,static_cast<int>(f.initial),AudioParameterChoiceAttributes().withAutomatable(automatic)));
    }
    for(unsigned i=0;i<slotCount;++i)for(unsigned j=0;j<spFieldCount;++j){const auto& f=spFields[j];
        const ParameterID id{spectralParameterId(i,j),fixedVersion};const auto name="EQ Spectral "+String(static_cast<int>(i+1))+" "+f.name;
        if(j==spEnabled){layout.add(std::make_unique<AudioParameterBool>(id,name,false,AudioParameterBoolAttributes().withAutomatable(automatic)));continue;}
        if(j==spSource){layout.add(std::make_unique<AudioParameterChoice>(id,name,StringArray{"Internal","Pre","External"},0,AudioParameterChoiceAttributes().withAutomatable(automatic)));continue;}
        NormalisableRange<float> r(f.lo,f.hi,f.step);
        if(j==spLow||j==spHigh||j==spAttack||j==spRelease)r.setSkewForCentre(f.initial);
        auto attrs=AudioParameterFloatAttributes().withLabel(j==spRatio?"":f.unit).withAutomatable(automatic);
        if(j==spRatio)attrs=attrs.withStringFromValueFunction([](float v,int){return String(v,1)+":1";}).withValueFromStringFunction([](const String& s){return s.upToFirstOccurrenceOf(":",false,false).getFloatValue();});
        layout.add(std::make_unique<AudioParameterFloat>(id,name,r,f.initial,attrs));
    }
    if(automatic)layout.add(std::make_unique<AudioParameterChoice>(ParameterID{hostBudgetId,11},"EQ Latency Budget (on prepare)",StringArray{"Minimum (on prepare)","4096 samples","Preset-ready (12000 samples)","20992 samples"},juce::jlimit(0,3,defaultBudgetChoice),AudioParameterChoiceAttributes().withAutomatable(false)));
    if(automatic)for(unsigned i=0;i<slotCount;++i)
        layout.add(std::make_unique<AudioParameterBool>(ParameterID{spectralNodeModeId(i),12},"EQ "+String(static_cast<int>(i+1))+" Spectral Mode",false,AudioParameterBoolAttributes().withAutomatable(automatic)));
    if(automatic)layout.add(std::make_unique<AudioParameterFloat>(ParameterID{hostAutoGainId,13},"EQ Auto Gain",NormalisableRange<float>(-12.f,12.f,.01f),0.f,AudioParameterFloatAttributes().withLabel("dB").withAutomatable(true)));
}
}
