#include "../DSP/Limiter/OutputPeakGuardResearch.h"
#include "../DSP/Limiter/LimiterEngine.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using synthcat::dsp::OutputPeakGuardResearch;
using synthcat::dsp::LimiterEngine;
using Sample=OutputPeakGuardResearch::Sample;
constexpr double pi=3.1415926535897932384626433832795;
static unsigned checks=0,failures=0;
static void check(bool ok,const char* name)
{
    ++checks;if(!ok){++failures;if(failures<=20)std::cerr<<name<<'\n';}
}
static std::vector<Sample> stimulus(unsigned mode)
{
    constexpr unsigned n=4096;
    std::vector<Sample> x(n);
    std::uint32_t s=0x9e3779b9u;
    if(mode==0)
    {
        for(unsigned i=0;i<n;++i)
            x[i]={static_cast<float>(.025*std::sin(2*pi*.11*i)),
                  static_cast<float>(.02*std::cos(2*pi*.31*i))};
    }
    else if(mode==1)
    {
        // Phase-sensitive sine and abrupt amplitude changes.
        for(unsigned i=0;i<n;++i)
        {
            const double a=i%1024<512?1.:.2;
            x[i]={static_cast<float>(a*std::sin(pi*.5*i+pi/4)),
                  static_cast<float>(a*.6*std::cos(2*pi*.19*i))};
        }
    }
    else if(mode==2)
    {
        // Real composite-engine output, short lookahead, fast release.
        auto e=std::make_unique<LimiterEngine>();
        LimiterEngine::Config c;c.lookahead=0;c.ceilingDb=-1.;c.releaseMs=5.;c.stereoLink=.5;
        if(!e->prepare(c))return {};
        for(unsigned i=0;i<n+e->latencySamples();++i)
        {
            s=s*1664525u+1013904223u;
            const float l=static_cast<float>(static_cast<int>(s>>16)-32768)/32768.f*(i%512<128?2.f:.25f);
            s=s*1664525u+1013904223u;
            const float r=static_cast<float>(static_cast<int>(s>>16)-32768)/32768.f*(i%701<70?1.5f:.125f);
            const auto f=e->process(i<n?l:0.f,i<n?r:0.f);
            if(f.valid)x[i-e->latencySamples()]=f.audio;
        }
    }
    else
    {
        // Extreme edge bank, coherent near Nyquist. Diagnostic only.
        for(unsigned i=0;i<n;++i)
        {
            double a=0.;
            for(unsigned k=2040;k<2048;++k)a+=std::cos(2*pi*k*(i-.5)/n);
            x[i]={static_cast<float>(a/8),static_cast<float>(-a/16)};
        }
    }
    return x;
}
int main(int argc,char** argv)
{
    const bool dump=argc==2&&std::string(argv[1])=="--dump";
    if(dump)std::cout<<std::setprecision(17);
    for(unsigned mode=0;mode<4;++mode)
    {
        const auto x=stimulus(mode);
        check(!x.empty(),"stimulus available");
        for(unsigned block:{128u,512u,1024u})
        {
            OutputPeakGuardResearch::Result r;
            const bool ok=OutputPeakGuardResearch::process(x,2,block,.8912509,.2,r);
            check(ok,"guard accepted");
            if(!ok)return 1;
            check(r.audio.size()==x.size()&&r.gain.size()==x.size(),"record length");
            check(r.verifiedPeak<=r.target,"verified finite grid ceiling");
            for(unsigned i=0;i<x.size();++i)
            {
                check(r.gain[i]>=0.&&r.gain[i]<=1.,"bounded shared gain");
                for(unsigned ch=0;ch<2;++ch)
                    check(r.audio[i][ch]==static_cast<float>(x[i][ch]*r.gain[i]),"aligned common gain");
                if(mode==0)check(r.gain[i]==1.&&r.audio[i]==x[i],"quiet identity");
                if(dump)std::cout<<mode<<','<<block<<','<<i<<','<<x[i][0]<<','<<x[i][1]<<','
                                 <<r.audio[i][0]<<','<<r.audio[i][1]<<','<<r.gain[i]<<'\n';
            }
        }
    }
    if(dump)return failures?1:0;
    OutputPeakGuardResearch::Result r;
    for(unsigned n:{0u,1u,127u,128u,129u,1024u,1025u})
    {
        std::vector<Sample> x(n,{.125f,.5f});
        check(OutputPeakGuardResearch::process(x,1,128,1.,0.,r),"short mono accepted");
        check(r.audio.size()==n&&r.verifiedPeak<=r.target,"short mono length and ceiling");
        for(auto v:r.audio)check(v[0]==.125f&&v[1]==0.f,"mono quiet identity");
    }
    std::vector<Sample> invalid(1,{std::numeric_limits<float>::quiet_NaN(),0.f});
    check(!OutputPeakGuardResearch::process(invalid,2,128,1.,0.,r),"invalid sample rejected");
    check(r.audio.size()==1025,"failure preserves result");
    check(!OutputPeakGuardResearch::process({},2,129,1.,0.,r),"invalid block");
    check(!OutputPeakGuardResearch::process({},2,128,0.,0.,r),"invalid ceiling");
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
