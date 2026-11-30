#include "../GUI/Modules/LimiterHistoryPlot.h"
#include <iostream>
#include <limits>
#include <memory>
using synthcat::gui::LimiterHistoryPlot;
using synthcat::dsp::LimiterHistory;
int main()
{
    auto s=std::make_unique<LimiterHistory::Snapshot>();
    LimiterHistoryPlot p;
    unsigned checks=0,failures=0;
    auto check=[&](bool ok){++checks;if(!ok)++failures;};
    p.update(*s,3,200);check(p.count==0&&!p.hasWet);
    s->secondsPerBin=.005;s->count=1;s->bins[0].flags=1;
    s->bins[0].inputPeak=2.f;s->bins[0].outputPeak=.5f;s->bins[0].totalGain=.25f;
    p.update(*s,1,100);check(p.count==100&&p.seconds==1.&&p.hasWet&&p.windowMinGain==.25f);
    for(unsigned i=0;i<99;++i)check(!p.columns[i].present);
    check(p.columns[99].wet()&&p.columns[99].input==2.f&&p.columns[99].output==.5f);
    s->count=2048;
    for(unsigned i=0;i<s->count;++i)
    {
        auto& b=s->bins[i];b={};b.flags=1;b.inputPeak=float(i);b.outputPeak=float(i)*.5f;
        b.ceilingMin=.4f;b.ceilingMax=.5f;b.totalGain=.8f;b.guardGain=.9f;
    }
    s->bins[2046].inputPeak=10000.f;s->bins[2046].totalGain=.1f;s->bins[2046].ceilingMin=.2f;
    s->bins[2047].flags=2;s->bins[2047].totalGain=.01f;
    for(unsigned duration:{1u,3u,10u})for(unsigned width:{1u,37u,600u,2000u})
    {
        p.update(*s,duration,width);
        check(p.count==std::min({1024u,width,duration*200u}));
        check(p.hasWet&&p.windowMinGain==.1f);
        float maxIn=0.f,minCeiling=1.f;
        for(unsigned i=0;i<p.count;++i)
        {
            check(p.columns[i].present);
            maxIn=std::max(maxIn,p.columns[i].input);minCeiling=std::min(minCeiling,p.columns[i].ceilingMin);
            if(i+1<p.count)check(p.columns[i].wet());
        }
        check(maxIn==10000.f&&minCeiling==.2f&&!p.columns[p.count-1].wet());
    }
    p.update(*s,3,0);check(p.count==0&&!p.hasWet);
    s->secondsPerBin=std::numeric_limits<double>::quiet_NaN();p.update(*s,3,100);check(p.count==0);
    s->secondsPerBin=.005;s->count=2049;p.update(*s,3,100);check(p.count==0);
    s->count=2;for(unsigned i=0;i<2;++i)s->bins[i].flags=8;
    p.update(*s,10,100);check(!p.hasWet&&!p.columns[99].wet());
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
