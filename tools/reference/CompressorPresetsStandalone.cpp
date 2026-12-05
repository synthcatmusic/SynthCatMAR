#include "Source/DSP/Dynamics/CompressorPresets.h"
#include "Source/GUI/Modules/CompressorHistoryView.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace synthcat::dynamics;
int main() {
    assert(!compressorPresetForId(0) && !compressorPresetForId(int(compressorPresets.size())+1) && !compressorPresetForId(-1));
    const std::array<float,7> lower{-80,1,0,.01f,1,0,0}, upper{0,40,24,1000,5000,100,1};
    for(int id=1;id<=int(compressorPresets.size());++id) {
        const auto* p=compressorPresetForId(id);assert(p && matchCompressorPreset(p->values,p->style)==id);
        for(std::size_t j=0;j<p->values.size();++j) {
            assert(p->values[j]>=lower[j]&&p->values[j]<=upper[j]);
            auto custom=p->values;custom[j]=std::numeric_limits<float>::quiet_NaN();assert(matchCompressorPreset(custom,p->style)==0);
        }
        auto custom=p->values;custom[0]-=.2f;assert(matchCompressorPreset(custom,p->style)==0);
    }
    synthcat::gui::CompressorHistoryView view;
    CompressorHistory::Snapshot live;
    assert(!view.freeze(live)); live.secondsPerBin=.01;live.count=100;live.end=100;live.bins[99].input[0]=.5f;
    assert(view.freeze(live)&&view.isFrozen());live.end=101;live.bins[99].input[0]=.75f;
    assert(view.display(live).end==100 && view.display(live).bins[99].input[0]==.5f);
    for(int s:{1,2,5}){view.setSeconds(s);assert(view.getSeconds()==s&&view.spanBins(live)==static_cast<unsigned>(s*100));}
    view.setSeconds(-1);assert(view.getSeconds()==5);view.resume();assert(!view.isFrozen()&&view.display(live).end==101);
    live.secondsPerBin=std::numeric_limits<double>::quiet_NaN();assert(view.spanBins(live)==2);
    std::cout<<"Factory presets, range/match/custom checks and freeze/time-scale state passed\n";
}
