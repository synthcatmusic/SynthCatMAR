#pragma once
#include "../DSP/EQ/AutomaticEQHostControls.h"
#include "../DSP/EQ/EQHostParameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
namespace synthcat::eq {
// EQ-only schema. Latency reservation deliberately remains a host setting.
struct EQPresetState { FixedHostControls controls; float bypass=0; float autoGainDb=0; };
inline constexpr unsigned legacyPresetFieldCount=2+slotCount*(fieldCount+spFieldCount)+fixedFieldCount;
inline constexpr unsigned nodePresetFieldCount=legacyPresetFieldCount+slotCount;
inline constexpr unsigned presetFieldCount=nodePresetFieldCount+1;
template<class State,class Visit> bool visitEQPreset(State& s,Visit&& visit,bool includeNodes=true,bool includeGain=true){
    if(!visit(juce::String(hostBypassId),s.bypass)||!visit(juce::String(hostPhaseId),s.controls.base.phase))return false;
    for(unsigned i=0;i<slotCount;++i){
        for(unsigned j=0;j<fieldCount;++j)if(!visit(bandParameterId(i,j),s.controls.base.bands[i][j]))return false;
        for(unsigned j=0;j<spFieldCount;++j)if(!visit(spectralParameterId(i,j),s.controls.spectral[i][j]))return false;
    }
    for(unsigned j=0;j<fixedFieldCount;++j)if(!visit(juce::String(fixedFields[j].id),s.controls.global[j]))return false;
    if(includeNodes)for(unsigned i=0;i<slotCount;++i)if(!visit(spectralNodeModeId(i),s.controls.nodeModes[i]))return false;
    if(includeGain&&!visit(juce::String(hostAutoGainId),s.autoGainDb))return false;
    return true;
}
inline bool validateEQPreset(const EQPresetState& p,double rate,unsigned channels,unsigned& required) noexcept {
    FixedEQConfiguration cfg;
    return (p.bypass==0||p.bypass==1)&&std::isfinite(p.autoGainDb)&&std::abs(p.autoGainDb)<=12.f&&decodeUnifiedHostControls(p.controls,rate,channels,cfg)&&LiveFixedLatencyEQBridge::requiredLatency(cfg,required);
}
inline bool captureEQPreset(juce::AudioProcessorValueTreeState& state,EQPresetState& out){
    EQPresetState next;
    if(!state.getParameter(hostBudgetId)||!visitEQPreset(next,[&](const juce::String& id,float& value){auto* raw=state.getRawParameterValue(id);if(!raw)return false;value=raw->load();return std::isfinite(value);}))return false;
    out=next;return true;
}
inline juce::String encodeEQPreset(const EQPresetState& p){
    auto fields=std::make_unique<juce::DynamicObject>();
    const bool includeGain=p.autoGainDb!=0.f;
    const bool includeNodes=includeGain||std::any_of(p.controls.nodeModes.begin(),p.controls.nodeModes.end(),[](float v){return v!=0.f;});
    visitEQPreset(p,[&](const juce::String& id,float value){fields->setProperty(juce::Identifier(id),double(value));return true;},includeNodes,includeGain);
    auto doc=std::make_unique<juce::DynamicObject>();doc->setProperty("format","SMT-EQ");doc->setProperty("version",includeGain?3:includeNodes?2:1);doc->setProperty("parameters",juce::var(fields.release()));
    return juce::JSON::toString(juce::var(doc.release()));
}
inline juce::Result decodeEQPreset(const juce::String& text,EQPresetState& out){
    if(text.getNumBytesAsUTF8()>256*1024)return juce::Result::fail("Preset exceeds 256 KiB");
    juce::var parsed;auto result=juce::JSON::parse(text,parsed);if(result.failed())return result;
    auto* doc=parsed.getDynamicObject();if(!doc||doc->getProperties().size()!=3||doc->getProperty("format").toString()!="SMT-EQ"||!doc->getProperty("version").isInt()||(int(doc->getProperty("version"))<1||int(doc->getProperty("version"))>3))return juce::Result::fail("Unsupported EQ preset format");
    const int version=int(doc->getProperty("version"));
    const bool includeNodes=version>=2,includeGain=version>=3;
    auto* fields=doc->getProperty("parameters").getDynamicObject();if(!fields||fields->getProperties().size()!=int(includeGain?presetFieldCount:includeNodes?nodePresetFieldCount:legacyPresetFieldCount))return juce::Result::fail("Incomplete or unknown parameter set");
    EQPresetState next;
    if(!visitEQPreset(next,[&](const juce::String& id,float& value){const auto& v=fields->getProperty(juce::Identifier(id));if(!(v.isDouble()||v.isInt()||v.isInt64()))return false;const double d=double(v);if(!std::isfinite(d)||std::abs(d)>std::numeric_limits<float>::max())return false;value=float(d);return true;},includeNodes,includeGain))return juce::Result::fail("Invalid or missing parameter");
    unsigned required=0;if(!validateEQPreset(next,includeNodes?384000.:48000.,2,required))return juce::Result::fail("Incompatible EQ configuration");
    out=next;return juce::Result::ok();
}
// All allocations, conversions and validation occur before sending gestures.
struct EQPresetWrite {juce::RangedAudioParameter* parameter;float normalised;};
inline juce::Result planEQPreset(juce::AudioProcessorValueTreeState& state,const EQPresetState& p,double rate,unsigned channels,unsigned reserve,std::vector<EQPresetWrite>& out,bool changedOnly=false){
    unsigned required=0;if(!validateEQPreset(p,rate,channels,required))return juce::Result::fail("Preset incompatible with current channel layout or EQ mode");
    if(!state.getParameter(hostBudgetId))return juce::Result::fail("Automatic EQ unavailable");
    if(required>reserve)return juce::Result::fail("Preset needs "+juce::String(required)+" samples; increase EQ reserve and prepare again");
    auto converted=p;std::vector<EQPresetWrite> next;next.reserve(presetFieldCount);
    if(!visitEQPreset(converted,[&](const juce::String& id,float& value){auto* param=state.getParameter(id);if(!param)return false;const auto& range=param->getNormalisableRange();if(value<range.start||value>range.end)return false;const auto* raw=state.getRawParameterValue(id);if(!raw)return false;const bool unchanged=changedOnly&&raw->load()==value;const auto normalized=param->convertTo0to1(value);if(!std::isfinite(normalized)||normalized<0||normalized>1)return false;value=param->convertFrom0to1(normalized);if(!unchanged&&param->getValue()!=normalized)next.push_back({param,normalized});return true;}))return juce::Result::fail("Preset parameter conversion failed");
    if(!validateEQPreset(converted,rate,channels,required)||required>reserve)return juce::Result::fail("Preset incompatible after parameter conversion");
    out=std::move(next);return juce::Result::ok();
}
}
