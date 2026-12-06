#include "PluginProcessor.h"
#include "DSP/EQ/AutomaticEQHostControls.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <optional>
#include <thread>
#include <vector>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <psapi.h>
#endif

namespace {
using Clock=std::chrono::steady_clock;
using Registry=synthcat::dsp::InstanceSpectrumRegistry;
constexpr int rate=48000,block=256;
constexpr unsigned warm=188,measured=375,polls=20,group=211;
constexpr double periodMs=1000.*block/rate;
double ms(Clock::duration d){return std::chrono::duration<double,std::milli>(d).count();}
struct Distribution {double mean=0.,p95=0.,p99=0.,maximum=0.;unsigned over=0;};
Distribution summarize(std::vector<double> v,double budget){
    if(v.empty())return {};
    std::sort(v.begin(),v.end());
    const auto at=[&](std::size_t p){return v[(p*v.size()+99)/100-1];};
    return {std::accumulate(v.begin(),v.end(),0.)/double(v.size()),at(95),at(99),v.back(),
        static_cast<unsigned>(std::count_if(v.begin(),v.end(),[&](double x){return x>budget;}))};
}
struct Memory {double privateMiB=0.,workingMiB=0.;};
std::optional<Memory> memory(){
#if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX c{};c.cb=sizeof(c);
    if(!::GetProcessMemoryInfo(::GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&c),sizeof(c)))return {};
    return Memory{double(c.PrivateUsage)/1048576.,double(c.WorkingSetSize)/1048576.};
#else
    return {};
#endif
}
std::optional<double> processCpuMs(){
#if JUCE_WINDOWS
    FILETIME creation{},exitTime{},kernel{},user{};
    if(!::GetProcessTimes(::GetCurrentProcess(),&creation,&exitTime,&kernel,&user))return {};
    const auto ticks=[](const FILETIME& t){return (std::uint64_t(t.dwHighDateTime)<<32)|std::uint64_t(t.dwLowDateTime);};
    return double(ticks(kernel)+ticks(user))*.0001;
#else
    return {};
#endif
}
struct Instance {
    explicit Instance(unsigned index):processor(SynthCatProcessor::ExperimentalMultiband::disabled,false,false,true,
        synthcat::eq::factoryPresetBudgetChoice),source(2,block),audio(2,block){
        for(int ch=0;ch<2;++ch)for(int j=0;j<block;++j)
            source.setSample(ch,j,float(.20*std::sin(6.283185307179586*double(j)*double(2+index)/block+ch*.3)));
    }
    ~Instance(){if(prepared)processor.releaseResources();}
    SynthCatProcessor processor;
    juce::AudioBuffer<float> source,audio;
    juce::MidiBuffer midi;
    std::uint64_t hash=14695981039346656037ull;
    int latency=0;
    bool prepared=false;
};
struct Result {
    std::vector<std::uint64_t> hashes;
    std::vector<int> latencies;
    bool valid=false;
};
void emit(const Distribution& d){std::cout<<','<<d.mean<<','<<d.p95<<','<<d.p99<<','<<d.maximum<<','<<d.over;}
void emitMemory(const std::optional<Memory>& m){
    if(m)std::cout<<','<<m->privateMiB<<','<<m->workingMiB;
    else std::cout<<",NA,NA";
}
Result run(unsigned count,bool sharing){
    Result result;
    const auto before=memory();
    std::vector<std::unique_ptr<Instance>> instances;instances.reserve(count);
    bool setup=true;
    for(unsigned i=0;i<count;++i){
        auto x=std::make_unique<Instance>(i);auto& p=x->processor;
        auto settings=p.getAnalysisSettings();settings.fftSize=4096;settings.smooth=true;p.setAnalysisSettings(settings);
        p.setNonRealtime(false);p.setRateAndBufferSizeDetails(rate,block);p.prepareToPlay(rate,block);
        x->prepared=true;x->latency=p.getLatencySamples();
        setup=setup&&p.eqStreamActive()&&p.requestInstanceGroup(sharing?group:0);
        instances.push_back(std::move(x));
    }
    const auto registered=[&]{
        for(auto& x:instances){
            const auto view=x->processor.readInstanceGroup();
            if(sharing?(!view.member||view.group!=group||view.local.id==0||view.peers.count!=count-1):
                       (view.member||x->processor.instanceIdentity()!=0))return false;
        }
        return true;
    };
    const auto deadline=Clock::now()+std::chrono::seconds(5);
    while(!registered()&&Clock::now()<deadline)std::this_thread::sleep_for(std::chrono::milliseconds(2));
    setup=setup&&registered();
    if(!setup){std::cerr<<"Instance benchmark setup failed: n="<<count<<" sharing="<<sharing<<'\n';return result;}
    std::vector<Registry::Id> identities;identities.reserve(count);
    for(auto& x:instances)identities.push_back(x->processor.instanceIdentity());
    if(sharing){
        auto sorted=identities;std::sort(sorted.begin(),sorted.end());
        if(sorted.front()==0||std::adjacent_find(sorted.begin(),sorted.end())!=sorted.end()){
            std::cerr<<"Duplicate/invalid registry identity\n";return result;
        }
    }
    const auto preparedMemory=memory();
    std::vector<double> service,completion,read;
    service.reserve(measured);completion.reserve(measured);read.reserve(polls);
    std::optional<double> cpuStart,cpuEnd;
    Clock::time_point measureStart{},measureEnd{};
    bool finite=true;
    const auto start=Clock::now()+std::chrono::milliseconds(100);
    const auto at=[&](double offsetMs){return start+std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double,std::milli>(offsetMs));};
    std::thread audio([&]{
        for(unsigned i=0;i<warm+measured;++i){
            const auto due=at(i*periodMs);
            std::this_thread::sleep_until(due);
            if(i==warm){measureStart=Clock::now();cpuStart=processCpuMs();}
            for(auto& x:instances)for(int ch=0;ch<2;++ch)x->audio.copyFrom(ch,0,x->source,ch,0,block);
            const auto begin=Clock::now();
            for(auto& x:instances)x->processor.processBlock(x->audio,x->midi);
            const auto end=Clock::now();
            if(i>=warm){
                service.push_back(ms(end-begin));completion.push_back(ms(end-due));
                // Outside the timed callback region. Same work in both arms.
                for(auto& x:instances)for(int ch=0;ch<2;++ch)for(int j=0;j<block;++j){
                    const float v=x->audio.getSample(ch,j);finite=finite&&std::isfinite(v);
                    std::uint32_t bits=0;static_assert(sizeof(bits)==sizeof(v));std::memcpy(&bits,&v,sizeof(bits));
                    x->hash=(x->hash^bits)*1099511628211ull;
                }
            }
        }
        measureEnd=Clock::now();cpuEnd=processCpuMs();
    });
    bool scopeValid=true;
    unsigned localFresh=0,peerFresh=0,allFreshPolls=0;
    std::vector<bool> everFresh(count,false);
    for(unsigned poll=0;poll<polls;++poll){
        std::this_thread::sleep_until(at(warm*periodMs+poll*100.));
        const auto begin=Clock::now();bool allFresh=sharing;
        for(unsigned i=0;i<count;++i){
            const auto view=instances[i]->processor.readInstanceGroup();
            if(!sharing){scopeValid=scopeValid&&!view.member&&view.peers.count==0;continue;}
            scopeValid=scopeValid&&view.member&&view.group==group&&view.local.id==identities[i]&&view.peers.count==count-1;
            localFresh+=unsigned(view.local.fresh);everFresh[i]=everFresh[i]||view.local.fresh;allFresh=allFresh&&view.local.fresh;
            if(view.local.fresh)scopeValid=scopeValid&&view.local.spectrum.sampleRate==rate&&view.local.spectrum.fftSize==4096;
            for(unsigned j=0;j<view.peers.count;++j){
                const auto& peer=view.peers.entries[j];
                scopeValid=scopeValid&&peer.id!=identities[i]&&std::find(identities.begin(),identities.end(),peer.id)!=identities.end();
                for(unsigned k=0;k<j;++k)scopeValid=scopeValid&&view.peers.entries[k].id!=peer.id;
                peerFresh+=unsigned(peer.fresh);allFresh=allFresh&&peer.fresh;
                if(peer.fresh)scopeValid=scopeValid&&peer.spectrum.sampleRate==rate&&peer.spectrum.fftSize==4096;
            }
        }
        read.push_back(ms(Clock::now()-begin));
        allFreshPolls+=unsigned(allFresh);
    }
    audio.join();
    const auto afterRun=memory();
    const double elapsed=ms(measureEnd-measureStart);
    std::uint64_t drops=0;bool latencyStable=true;
    for(auto& x:instances){
        auto& p=x->processor;drops+=p.analysisDroppedSamples();latencyStable=latencyStable&&p.getLatencySamples()==x->latency;
        result.hashes.push_back(x->hash);result.latencies.push_back(x->latency);
    }
    const auto teardownStart=Clock::now();
    instances.clear(); // destructor releases each processor after audio join
    const double teardownMs=ms(Clock::now()-teardownStart);
    const bool clean=synthcat::dsp::instanceSpectrumRegistry().read().count==0;
    const auto afterTeardown=memory();
    const bool observed=!sharing||std::all_of(everFresh.begin(),everFresh.end(),[](bool v){return v;});
    // Freshness and drops are reported, not timing-based pass gates.
    result.valid=finite&&latencyStable&&scopeValid&&clean&&service.size()==measured&&read.size()==polls;
    std::cout<<count<<','<<sharing<<','<<rate<<','<<block<<','<<periodMs<<','<<service.size()<<','<<elapsed;
    emit(summarize(service,periodMs));emit(summarize(completion,periodMs));emit(summarize(read,100.));
    if(cpuStart&&cpuEnd&&*cpuEnd>=*cpuStart&&elapsed>0.)std::cout<<','<<100.*(*cpuEnd-*cpuStart)/elapsed;
    else std::cout<<",NA";
    emitMemory(before);emitMemory(preparedMemory);emitMemory(afterRun);emitMemory(afterTeardown);
    std::cout<<','<<drops<<','<<localFresh<<','<<(sharing?polls*count:0)<<','<<peerFresh<<','<<(sharing?polls*count*(count-1):0)
        <<','<<allFreshPolls<<','<<observed<<','<<finite<<','<<latencyStable<<','<<scopeValid<<','<<clean<<','<<teardownMs<<','<<result.valid<<'\n'<<std::flush;
    return result;
}
}

int runInstanceBenchmark(bool reverse){
    std::cout<<std::fixed<<std::setprecision(3);
    std::cout<<"instances,sharing,rate,block,period_ms,blocks,elapsed_ms"
        ",service_mean_ms,service_p95_ms,service_p99_ms,service_max_ms,service_over"
        ",completion_mean_ms,completion_p95_ms,completion_p99_ms,completion_max_ms,completion_over"
        ",group_poll_mean_ms,group_poll_p95_ms,group_poll_p99_ms,group_poll_max_ms,group_poll_over100ms"
        ",process_cpu_pct_one_core,base_private_mib,base_working_mib,prepared_private_mib,prepared_working_mib"
        ",end_private_mib,end_working_mib,teardown_private_mib,teardown_working_mib"
        ",session_drops,local_fresh,local_opportunities,peer_fresh,peer_opportunities,all_fresh_polls,each_observed"
        ",finite,latency_stable,scope_valid,registry_clean,teardown_ms,valid\n"<<std::flush;
    std::vector<unsigned> counts{1,2,4,8,16};
    if(reverse)std::reverse(counts.begin(),counts.end());
    bool ok=true;
    for(unsigned n:counts){
        Result off,on;
        // Counterbalance the order per instance count; reverse mode swaps it.
        const bool onFirst=((n==2||n==8)!=reverse);
        if(onFirst){on=run(n,true);off=run(n,false);}
        else{off=run(n,false);on=run(n,true);}
        const bool hashes=off.valid&&on.valid&&off.hashes.size()==n&&off.hashes==on.hashes;
        const bool latency=off.valid&&on.valid&&off.latencies.size()==n&&off.latencies==on.latencies;
        std::cerr<<"Instance A/B n="<<n<<" output_digest_match="<<hashes<<" latency_match="<<latency<<'\n';
        ok=ok&&hashes&&latency;
        if(!off.valid||!on.valid){std::cerr<<"Stopping after invalid case\n";break;}
    }
    std::cerr<<"INSTANCE BENCHMARK "<<(ok?"PASS":"FAIL")<<'\n';
    return ok?0:1;
}
