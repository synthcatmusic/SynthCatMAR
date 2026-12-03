#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <cmath>
#include <locale>
#include <sstream>
#include <vector>
#include <algorithm>

namespace synthcat::state {
struct ParameterSpec {
    juce::String id;
    float minimum, maximum, defaultValue;
};
// Called only on state restore, never the audio processing path. Keep the
// first correctly typed child of each known ID; unknown children survive.
// A single pass indexes children instead of rescanning the tree per parameter.
inline void canonicaliseParameters(juce::ValueTree tree,const std::vector<ParameterSpec>& specs) {
    juce::HashMap<juce::String,int> index;
    std::vector<juce::ValueTree> found(specs.size());
    for(size_t i=0;i<specs.size();++i)index.set(specs[i].id,static_cast<int>(i));
    for(int i=0;i<tree.getNumChildren();){
        auto child=tree.getChild(i);const auto id=child.getProperty("id").toString();
        if(!index.contains(id)){++i;continue;}
        auto& first=found[static_cast<size_t>(index[id])];
        if(first.isValid()||!child.hasType("PARAM"))tree.removeChild(i,nullptr);
        else{first=child;++i;}
    }
    for(size_t i=0;i<specs.size();++i){
        const auto& spec=specs[i];auto& value=found[i];
        if(!value.isValid()){
            value=juce::ValueTree("PARAM");value.setProperty("id",spec.id,nullptr);tree.appendChild(value,nullptr);
        }
        const auto text=value.getProperty("value").toString().trim();
        double number=0.;bool valid=false;
        if(text.isNotEmpty()&&text.length()<=128){
            std::istringstream input(text.toStdString());input.imbue(std::locale::classic());input>>number;
            valid=!input.fail()&&input.eof()&&std::isfinite(number);
        }
        // Store a numeric var, not the original string: APVTS must consume
        // exactly the number accepted by the locale-independent parser.
        value.setProperty("value",valid?std::clamp(number,double(spec.minimum),double(spec.maximum)):double(spec.defaultValue),nullptr);
    }
}
}
