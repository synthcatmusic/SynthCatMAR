#include "PluginEditor.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <thread>
#include <vector>

namespace
{
using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::duration<double>;
struct Stats { double mean=0, p50=0, p95=0, maximum=0; unsigned over=0; };
Stats stats(std::vector<double> v,double budget)
{
    if(v.empty()) return {};
    std::sort(v.begin(),v.end());
    const auto quantile=[&](double q){return v[static_cast<std::size_t>(std::ceil(q*static_cast<double>(v.size())))-1];};
    return {std::accumulate(v.begin(),v.end(),0.)/static_cast<double>(v.size()),quantile(.5),quantile(.95),v.back(),
            static_cast<unsigned>(std::count_if(v.begin(),v.end(),[&](double x){return x>budget;}))};
}
struct Case { const char* view; int width,height,instances,rate,block,fft; bool active,resize; bool transient=false, transientBypass=true; };
void set(SynthCatProcessor& p,const char* id,float v)
{
    auto* param=p.apvts.getParameter(id);
    param->setValueNotifyingHost(param->convertTo0to1(v));
}
struct Instance
{
    SynthCatProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    juce::AudioBuffer<float> buffer;
    juce::MidiBuffer midi;
};
void printStats(const Stats& s)
{
    std::cout<<','<<s.mean<<','<<s.p50<<','<<s.p95<<','<<s.maximum<<','<<s.over;
}
bool run(const Case& c)
{
    namespace id=synthcat::params::id;
    const bool visible=c.width>0;
    const double period=static_cast<double>(c.block)/c.rate, framePeriod=1./30.;
    const int warmSeconds=c.transient?6:0;
    const int measureSeconds=c.transient?2:1;
    const int warmBlocks=static_cast<int>(std::ceil((c.transient?static_cast<double>(warmSeconds):.5)/period));
    const int blocks=static_cast<int>(std::ceil(measureSeconds/period));
    const int measuredFrames=30*measureSeconds;
    std::vector<std::unique_ptr<Instance>> instances;
    juce::AudioBuffer<float> source(2,c.block);
    for(int i=0;i<c.block;++i) for(int ch=0;ch<2;++ch)
        source.setSample(ch,i,static_cast<float>(.35*std::sin(6.283185307179586*static_cast<double>(i*3)/c.block+ch*.3)));
    juce::AudioBuffer<float> burst(2,c.rate);
    if(c.transient)for(int i=0;i<c.rate;++i){
        const double t=static_cast<double>(i)/c.rate, phase=std::fmod(t,.25);
        const double env=.08+.27*std::exp(-phase*30.);
        for(int ch=0;ch<2;++ch)burst.setSample(ch,i,static_cast<float>(env*std::sin(6.283185307179586*110.*t+ch*.3)));
    }
    for(int i=0;i<c.instances;++i)
    {
        auto x=std::make_unique<Instance>(); auto& p=x->processor;
        if(c.active)
        {
            set(p,id::saturationBypass,0);set(p,id::saturationDrive,6);
            set(p,id::compressorBypass,0);set(p,id::compressorThreshold,-24);
            set(p,id::limiterBypass,0);set(p,id::limiterDrive,3);
        }
        if(c.transient){
            set(p,id::transientBypass,c.transientBypass?1.f:0.f);
            set(p,id::transientAttack,6.f);set(p,id::transientSustain,-4.f);set(p,id::transientMix,75.f);
        }
        p.setRateAndBufferSizeDetails(c.rate,c.block);p.prepareToPlay(c.rate,c.block);
        auto config=p.getAnalysisSettings();config.fftSize=c.fft;config.smooth=true;p.setAnalysisSettings(config);
        x->buffer.setSize(2,c.block);
        if(visible)
        {
            x->editor.reset(p.createEditor());auto* e=dynamic_cast<SynthCatEditor*>(x->editor.get());
            if(!e)return false;
            e->setSize(c.width,c.height);
            const juce::String view(c.view);
            e->setAnalysisVisible(view=="spectrum");
            if(view=="compressor" || view=="compressor_history") e->setCompressorVisible(true);
            if(view=="compressor_history")
            {
                auto* panel=e->findChildWithID("compressor_panel");
                auto* button=panel?dynamic_cast<juce::TextButton*>(panel->findChildWithID("compressor_history_view")):nullptr;
                if(!button || !button->onClick)return false;
                button->onClick();
            }
            if(view=="limiter") e->setLimiterVisible(true);
            if(c.transient){
                e->setTransientVisible(true);
                if(view=="transient_history"){
                    auto* panel=e->findChildWithID("transient_shaper_panel");
                    auto* button=panel?dynamic_cast<juce::TextButton*>(panel->findChildWithID("transient_history_view")):nullptr;
                    auto* scale=panel?dynamic_cast<juce::ComboBox*>(panel->findChildWithID("transient_history_scale")):nullptr;
                    if(!button||!button->onClick||!scale)return false;
                    button->onClick();scale->setSelectedId(5,juce::sendNotificationSync);
                }
            }
        }
        instances.push_back(std::move(x));
    }
    std::vector<double> service,completion,refresh,render;
    service.reserve(static_cast<std::size_t>(blocks));completion.reserve(service.capacity());
    refresh.reserve(static_cast<std::size_t>(measuredFrames));render.reserve(refresh.capacity());
    bool finite=true,imagesValid=true;
    const auto start=Clock::now()+std::chrono::milliseconds(100);
    const auto at=[&](double s){return start+std::chrono::duration_cast<Clock::duration>(Seconds(s));};
    std::thread audio([&]{
        for(int i=0;i<warmBlocks+blocks;++i)
        {
            const auto deadline=at(static_cast<double>(i)*period);
            std::this_thread::sleep_until(deadline);
            if(c.transient){
                for(int ch=0;ch<2;++ch)for(int j=0;j<c.block;++j)
                    source.setSample(ch,j,burst.getSample(ch,static_cast<int>((static_cast<std::int64_t>(i)*c.block+j)%c.rate)));
            }
            for(auto& x:instances)for(int ch=0;ch<2;++ch)x->buffer.copyFrom(ch,0,source,ch,0,c.block);
            const auto begin=Clock::now();
            for(auto& x:instances)x->processor.processBlock(x->buffer,x->midi);
            const auto end=Clock::now();
            if(i>=warmBlocks){service.push_back(1e6*Seconds(end-begin).count());completion.push_back(1e6*Seconds(end-deadline).count());}
            for(auto& x:instances)for(int ch=0;ch<2;++ch)for(int j=0;j<c.block;++j)finite=finite&&std::isfinite(x->buffer.getSample(ch,j));
        }
    });
    bool historyFull=true;
    for(int frame=c.transient?-30*warmSeconds:-15;frame<measuredFrames;++frame)
    {
        if(!visible)break;
        std::this_thread::sleep_until(at(warmBlocks*period+frame*framePeriod));
        const auto begin=Clock::now();
        for(auto& x:instances)
        {
            auto& e=static_cast<SynthCatEditor&>(*x->editor);
            if(c.resize)e.setSize(frame%2==0?c.width:880,frame%2==0?c.height:560);
            e.refreshMetersNow();
            if(c.transient&&frame>=0){
                const auto* panel=dynamic_cast<const synthcat::gui::TransientShaperPanel*>(e.findChildWithID("transient_shaper_panel"));
                historyFull=historyFull&&panel&&panel->hasLiveGain();
                if(panel&&juce::String(c.view)=="transient_history")historyFull=historyFull&&panel->historyCount()==synthcat::dynamics::TransientShaperHistory::capacity;
            }
        }
        const auto mid=Clock::now();
        for(auto& x:instances)
        {
            auto& e=*x->editor;const auto image=e.createComponentSnapshot(e.getLocalBounds(),true,1.f);
            imagesValid=imagesValid&&image.isValid()&&image.getWidth()==e.getWidth()&&image.getHeight()==e.getHeight();
        }
        const auto end=Clock::now();
        if(frame>=0){refresh.push_back(1e6*Seconds(mid-begin).count());render.push_back(1e6*Seconds(end-begin).count());}
    }
    audio.join();
    std::uint64_t drops=0;
    bool live=historyFull;
    for(auto& x:instances)
    {
        if(visible&&juce::String(c.view)=="spectrum")live=live&&static_cast<SynthCatEditor&>(*x->editor).analysisHasLiveFrame();
        drops+=x->processor.analysisDroppedSamples();x->editor.reset();x->processor.releaseResources();
    }
    std::cout<<c.view<<','<<c.width<<','<<c.height<<','<<c.instances<<','<<c.rate<<','<<c.block<<','<<c.fft<<','<<c.active<<','<<c.resize<<','<<service.size()<<','<<render.size()<<','<<period*1e6;
    printStats(stats(service,period*1e6));printStats(stats(completion,period*1e6));printStats(stats(refresh,framePeriod*1e6));printStats(stats(render,framePeriod*1e6));
    std::cout<<','<<drops<<','<<finite<<','<<imagesValid<<','<<live<<'\n'<<std::flush;
    return finite&&imagesValid&&live&&service.size()==static_cast<std::size_t>(blocks)&&render.size()==(visible?static_cast<std::size_t>(measuredFrames):0u);
}
}

int runPluginBenchmark(bool transientOnly, bool reverse)
{
    std::cout<<std::fixed<<std::setprecision(3);
    std::cout<<"view,width,height,instances,rate,block,fft,active,resize,audio_n,frames,period_us"
        ",audio_mean_us,audio_p50_us,audio_p95_us,audio_max_us,audio_over"
        ",completion_mean_us,completion_p50_us,completion_p95_us,completion_max_us,completion_over"
        ",refresh_mean_us,refresh_p50_us,refresh_p95_us,refresh_max_us,refresh_over"
        ",frame_mean_us,frame_p50_us,frame_p95_us,frame_max_us,frame_over,dropped_samples,finite,images_valid,spectrum_live\n";
    bool ok=true;
    std::vector<Case> cases{
        {"closed",0,0,1,48000,256,4096,false,false},
        {"closed",0,0,1,48000,256,4096,true,false},
        {"loudness",880,560,1,48000,256,4096,true,false},
        {"compressor",880,560,1,48000,256,4096,true,false},
        {"compressor_history",880,560,1,48000,256,4096,true,false},
        {"limiter",1400,800,1,48000,256,4096,true,false},
        {"spectrum",1400,800,1,48000,256,32768,true,false},
        {"compressor",1400,800,1,48000,256,4096,true,true},
        {"closed",0,0,3,48000,256,4096,true,false},
        {"compressor",880,560,3,48000,256,4096,true,false},
        {"spectrum",1400,800,1,96000,128,32768,true,false}};
    if(transientOnly)cases={
        {"transient_closed_bypassed",0,0,1,48000,256,4096,true,false,true,true},
        {"transient_closed_active",0,0,1,48000,256,4096,true,false,true,false},
        {"transient_meter",880,560,1,48000,256,4096,true,false,true,false},
        {"transient_history",880,560,1,48000,256,4096,true,false,true,false},
        {"transient_history",880,560,3,48000,256,4096,true,false,true,false},
        {"transient_history",1400,800,1,96000,128,4096,true,false,true,false}};
    if(reverse)std::reverse(cases.begin(),cases.end());
    for(const Case& c:cases)ok=run(c)&&ok;
    return ok?0:1;
}
