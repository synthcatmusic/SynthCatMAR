#include "Source/DSP/Dynamics/TransientShaperPresets.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <string_view>
using namespace synthcat::dynamics;
int main(){
    assert(!transientPresetForId(0)&&!transientPresetForId(-1)&&!transientPresetForId(7)&&!transientPresetForId(100));
    for(int id=1;id<=6;++id){
        const auto* p=transientPresetForId(id);assert(p&&p->name&&*p->name);
        assert(matchTransientPreset(p->values)==id);
        for(int other=1;other<id;++other)assert(std::string_view(p->name)!=transientPresetForId(other)->name);
        for(unsigned j=0;j<3;++j){
            const float lo=j==2?0.f:-12.f,hi=j==2?100.f:12.f;
            assert(p->values[j]>=lo&&p->values[j]<=hi);
            assert(std::abs(p->values[j]*10.f-std::round(p->values[j]*10.f))<.001f);
            auto v=p->values;v[j]+=.0001f;assert(matchTransientPreset(v)==id);
            v=p->values;v[j]+=.1f;assert(matchTransientPreset(v)==0);
            v=p->values;v[j]=std::numeric_limits<float>::quiet_NaN();assert(matchTransientPreset(v)==0);
            v=p->values;v[j]=std::numeric_limits<float>::infinity();assert(matchTransientPreset(v)==0);
        }
    }
    assert(matchTransientPreset({0.f,0.f,100.f})==1);
    std::cout<<"Six unique presets: IDs, host ranges, matching tolerance and invalid values passed\n";
}
