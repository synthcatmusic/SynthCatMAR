// Standalone benchmark of production DSP headers. No JUCE or DAW required.
#include "../../Source/DSP/Saturation/SaturationEngine.h"
#include "../../Source/DSP/Saturation/SaturationReferenceTable.h"
#include "../../Source/DSP/Analysis/AnalysisWorker.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace synthcat::dsp;
using Clock = std::chrono::steady_clock;

namespace
{
    volatile double sink = 0;
    constexpr double pi = 3.14159265358979323846;
    constexpr std::array<double,6> rates {44100,48000,88200,96000,176400,192000};
    constexpr std::array<SaturationFactor,3> factors {SaturationFactor::x2,SaturationFactor::x4,SaturationFactor::x8};
    double elapsedUs(Clock::time_point start)
    { return std::chrono::duration<double,std::micro>(Clock::now()-start).count(); }

    void report(const char* suite,const char* mode,double rate,unsigned block,unsigned factor,int model,
                std::vector<double>& times,double deadline,double checksum)
    {
        if(times.empty() || !std::isfinite(checksum) || deadline<=0)
            throw std::runtime_error("Invalid benchmark result");
        double sum=0;
        for(double t:times) { if(!std::isfinite(t)||t<0) throw std::runtime_error("Invalid timing"); sum+=t; }
        std::sort(times.begin(),times.end());
        const auto quantile=[&](double q){return times[static_cast<std::size_t>(std::ceil(q*times.size()))-1];};
        const auto misses=std::count_if(times.begin(),times.end(),[&](double t){return t>deadline;});
        const double mean=sum/static_cast<double>(times.size());
        std::cout<<suite<<','<<mode<<','<<rate<<','<<block<<','<<factor<<','<<model<<','<<times.size()<<','
                 <<deadline<<','<<mean<<','<<quantile(.5)<<','<<quantile(.95)<<','<<times.back()<<','
                 <<100*mean/deadline<<','<<100*times.back()/deadline<<','<<misses<<','<<checksum<<'\n';
        sink=checksum;
    }

    void saturation(const SaturationReferenceTable& table)
    {
        // Constant per-case workload, and repeated parameter/model transitions.
        // "warm_bypass" disables the engine output, not computation of its wet path.
        for(double rate:rates)
            for(auto factor:factors)
                for(unsigned n:{64u,256u,1024u})
                    for(int mode=0;mode<6;++mode)
                    {
                        const bool bypass=mode==4, stress=mode==5;
                        const auto model=static_cast<SaturationModel>(mode<4?mode:0);
                        const SaturationTargets base{12,.8,.35,.85,0};
                        auto engine=std::make_unique<SaturationEngine>();
                        engine->prepare(rate,factor,base,model,!bypass);
                        std::vector<float> l(n),r(n);
                        std::vector<double> times;times.reserve(64);
                        float* channels[]={l.data(),r.data()};
                        double checksum=0;
                        std::uint64_t pos=0;
                        for(unsigned b=0;b<80;++b)
                        {
                            for(unsigned i=0;i<n;++i,++pos)
                            {
                                const double t=static_cast<double>(pos)/rate;
                                l[i]=static_cast<float>(.45*std::sin(2*pi*997*t)+.18*std::sin(2*pi*6131*t));
                                r[i]=static_cast<float>(.42*std::sin(2*pi*997*t+.2)+.16*std::sin(2*pi*6131*t));
                            }
                            auto targets=base;
                            auto current=model;
                            if(stress)
                            {
                                targets.driveDb=static_cast<double>((b*7)%25);
                                targets.character=b%2?.8:-.8;
                                current=static_cast<SaturationModel>(b%4);
                            }
                            const auto start=Clock::now();
                            engine->setTargets(targets,current,!bypass,!bypass,
                                               bypass?1.:table.gain(targets,current));
                            engine->process(channels,2,n);
                            const auto us=elapsedUs(start);
                            if(b>=16)times.push_back(us);
                            for(unsigned i=0;i<n;++i)
                            {
                                if(!std::isfinite(l[i])||!std::isfinite(r[i]))
                                    throw std::runtime_error("Nonfinite saturation output");
                                checksum+=l[i]+r[i];
                            }
                        }
                        report("saturation",bypass?"warm_bypass":stress?"automation":"steady_auto_gain",
                               rate,n,static_cast<unsigned>(factor),mode<4?mode:-1,times,1e6*n/rate,checksum);
                    }
    }

    void analysis()
    {
        for(double rate:rates)
            for(unsigned n:{1024u,2048u,4096u,8192u,16384u,32768u})
                for(bool smooth:{false,true})
                {
                    auto assembler=std::make_unique<AnalysisAssembler>();
                    auto snapshot=std::make_unique<AnalysisFrame>();
                    if(!assembler->prepare(rate,n,smooth))throw std::runtime_error("Assembler prepare failed");
                    const auto hop=analysisHop(n);
                    std::vector<AnalysisSample> input(n+18u*hop);
                    for(std::size_t i=0;i<input.size();++i)
                    {
                        const double t=static_cast<double>(i)/rate;
                        const float l=static_cast<float>(.45*std::sin(2*pi*997*t)+.1*std::sin(2*pi*6131*t));
                        const float r=static_cast<float>(.42*std::sin(2*pi*997*t+.2));
                        input[i]={static_cast<std::uint64_t>(i),l,r,.8f*l,.8f*r};
                    }
                    unsigned publications=0;
                    auto publish=[&](const AnalysisFrame& f){copyActiveAnalysisFrame(*snapshot,f);++publications;};
                    for(unsigned i=0;i<n;++i)assembler->push(input[i],0,publish);
                    if(publications!=1||!snapshot->valid)throw std::runtime_error("Invalid first frame");
                    std::vector<double> times;times.reserve(16);
                    double checksum=0;
                    for(unsigned frame=0;frame<18;++frame)
                    {
                        const auto start=Clock::now();
                        for(unsigned i=0;i<hop;++i)assembler->push(input[n+frame*hop+i],0,publish);
                        const auto us=elapsedUs(start);
                        if(frame>=2)times.push_back(us);
                        if(!snapshot->valid||publications!=frame+2||snapshot->endPosition!=n+(frame+1)*hop)
                            throw std::runtime_error("Unexpected frame cadence");
                        // Read every active bin so the payload copy remains observable.
                        for(unsigned ch=0;ch<4;++ch)
                            for(unsigned k=0;k<=n/2;++k)
                                checksum+=snapshot->spectrum[ch][k]+snapshot->peak[ch][k];
                    }
                    report("analysis",smooth?"power_average":"raw",rate,n,0,-1,times,1e6*hop/rate,checksum);
                }
    }
}

int main()
{
    try
    {
        std::cout<<std::setprecision(10);
        std::cout<<"suite,mode,rate_hz,block_or_fft,factor,model,observations,budget_us,mean_us,p50_us,p95_us,max_us,mean_budget_pct,max_budget_pct,over_budget,checksum\n";
        const auto start=Clock::now();
        const auto& table=saturationReferenceTable();
        std::cerr<<"reference_table_init_us="<<elapsedUs(start)
                 <<"\nengine_bytes="<<sizeof(SaturationEngine)
                 <<"\nreference_table_bytes="<<sizeof(SaturationReferenceTable)
                 <<"\nassembler_bytes_excluding_heap="<<sizeof(AnalysisAssembler)<<'\n';
        saturation(table);
        analysis();
        return 0;
    }
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
