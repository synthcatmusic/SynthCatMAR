#pragma once
#include "CompressorSidechainFilter.h"

namespace synthcat::dynamics {
// Three independent filter histories. Apply filtering before rectification;
// never filter the magnitude blend. Inactive/missing keys advance with zero.
class CompressorFilteredKey {
public:
    void prepare(double fs,SidechainFilterSettings s={}) noexcept {
        for(auto& f:filters)f.prepare(fs,s);
    }
    void setTargets(SidechainFilterSettings s) noexcept {
        for(auto& f:filters)f.setTargets(s);
    }
    void reset() noexcept {for(auto& f:filters)f.reset();}
    std::array<double,2> local(double l,double r) noexcept {return filters[0].process(l,r);}
    std::array<double,2> auxiliary(unsigned index,double l,double r,bool available,
                                   const std::array<double,2>& fallback) noexcept {
        if(index==0||index>=filters.size())return fallback;
        auto y=filters[index].process(available?l:0.,available?r:0.);
        return available?y:fallback;
    }
private:
    std::array<CompressorSidechainFilter,3> filters;
};
}
