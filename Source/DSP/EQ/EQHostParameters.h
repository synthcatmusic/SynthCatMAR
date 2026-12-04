#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
namespace synthcat::eq {
inline constexpr const char* hostAutoGainId="eq_auto_gain_db";
juce::String bandParameterId(unsigned i,unsigned f);
juce::String spectralParameterId(unsigned i,unsigned f);
juce::String spectralNodeModeId(unsigned i);
void appendHostParameters(juce::AudioProcessorValueTreeState::ParameterLayout& layout, bool fixedTopology=false, bool automatic=false, int defaultBudgetChoice=0);
}
