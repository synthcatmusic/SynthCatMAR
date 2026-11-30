#include "../DSP/Limiter/LimiterPresets.h"
#include <iostream>
#include <limits>
#include <string_view>
using namespace synthcat::dsp;
int main()
{
    unsigned checks=0,failures=0;
    auto check=[&](bool ok){++checks;if(!ok)++failures;};
    check(limiterPresets.size()==8);
    check(limiterPresetForId(-1)==nullptr&&limiterPresetForId(0)==nullptr&&limiterPresetForId(9)==nullptr);
    check(matchLimiterPreset({-1.f,5.f,150.f,100.f})==1);
    for(int id=1;id<=8;++id)
    {
        const auto* p=limiterPresetForId(id);
        check(p!=nullptr);if(!p)continue;
        check(std::string_view(p->name).size()>0&&std::string_view(p->description).size()>0);
        auto v=p->values;
        check(v[0]>=-24.f&&v[0]<=0.f&&v[1]>=0.f&&v[1]<=20.f&&v[2]>=5.f&&v[2]<=2000.f&&v[3]>=0.f&&v[3]<=100.f);
        for(unsigned j=0;j<4;++j)
        {
            const float scale=j<2?10.f:1.f;
            check(std::abs(v[j]*scale-std::round(v[j]*scale))<.001f);
            auto near=v;near[j]+=.0002f;check(matchLimiterPreset(near)==id);
            auto edit=v;edit[j]+=j<2?.1f:1.f;check(matchLimiterPreset(edit)==0);
            auto bad=v;bad[j]=std::numeric_limits<float>::quiet_NaN();check(matchLimiterPreset(bad)==0);
            bad[j]=std::numeric_limits<float>::infinity();check(matchLimiterPreset(bad)==0);
        }
        check(matchLimiterPreset(v)==id);
        for(int other=id+1;other<=8;++other)
        {
            const auto* q=limiterPresetForId(other);
            check(std::string_view(p->name)!=q->name&&v!=q->values);
        }
    }
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
