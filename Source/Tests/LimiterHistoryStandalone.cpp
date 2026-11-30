#include "../DSP/Limiter/LimiterHistory.h"
#include <iostream>
#include <memory>
#include <thread>
#include <limits>
#include <atomic>
using synthcat::dsp::LimiterHistory;
int main()
{
    auto h=std::make_unique<LimiterHistory>();
    auto s=std::make_unique<LimiterHistory::Snapshot>();
    unsigned checks=0,failures=0;
    auto check=[&](bool ok){++checks;if(!ok)++failures;};
    for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.})
    {
        h->prepare(rate);
        const auto n=static_cast<unsigned>(std::llround(rate*.005));
        check(h->read(*s)&&s->count==0);
        for(unsigned i=0;i<n;++i)h->push(i==n-1?-2.f:.1f,.5f,i==0?.5:1.,i==1?.25:1.,i==2?.4:1.);
        check(h->read(*s)&&s->count==1&&s->secondsPerBin==n/rate);
        const auto b=s->bins[0];
        check(b.inputPeak==2.f&&b.outputPeak==.5f&&b.limiterGain==.5f&&b.guardGain==.25f&&b.totalGain==.4f);
        h->reset();check(h->read(*s)&&s->count==0);
        for(unsigned i=0;i<n;++i)h->push(.8f,.9f,.5,.5,.25,.2f,i==0?.25f:.5f,i==0?4u:1u);
        check(h->read(*s)&&s->count==1&&s->bins[0].outputPeak==.9f&&s->bins[0].wetOutputPeak==.2f
              &&s->bins[0].ceilingMin==.25f&&s->bins[0].ceilingMax==.5f&&s->bins[0].flags==5u
              &&s->bins[0].lastTotalGain==.25f);
    }
    h->prepare(48000.);
    for(unsigned b=0;b<LimiterHistory::capacity+8;++b)
        for(unsigned i=0;i<240;++i)h->push(static_cast<float>(b),.25f,1.,1.,1.);
    check(h->read(*s)&&s->count==LimiterHistory::capacity);
    for(unsigned i=0;i<s->count;++i)check(s->bins[i].inputPeak==static_cast<float>(i+8));
    h->reset();
    for(unsigned i=0;i<240;++i)h->push(std::numeric_limits<float>::infinity(),-.2f,-1.,2.,.5);
    check(h->read(*s)&&s->count==1&&s->bins[0].inputPeak==0.f&&s->bins[0].limiterGain==0.f&&s->bins[0].guardGain==1.f);
    h->reset();
    std::atomic<bool> done{false};
    std::thread writer([&]{
        for(unsigned b=1;b<=10000;++b)
        {
            if(b%997==0)h->reset();
            for(unsigned i=0;i<240;++i)h->push(static_cast<float>(b),static_cast<float>(b)*2.f,.5,.5,.25,static_cast<float>(b)*.5f,.5f,2u);
        }
        done.store(true);
    });
    do
    {
        if(h->read(*s))
            for(unsigned i=0;i<s->count;++i)
            {
                const auto b=s->bins[i];
                check(b.outputPeak==2*b.inputPeak&&b.limiterGain==.5f&&b.guardGain==.5f&&b.totalGain==.25f&&b.wetOutputPeak==.5f*b.inputPeak&&b.flags==2u&&b.ceilingMin==.5f&&b.ceilingMax==.5f);
                if(i>0)check(b.inputPeak==s->bins[i-1].inputPeak+1.f);
            }
    }while(!done.load());
    writer.join();
    check(h->read(*s)&&s->count>0&&s->bins[s->count-1].inputPeak==10000.f);
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
