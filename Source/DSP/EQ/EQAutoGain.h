#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace synthcat::eq {
// Single audio owner. Fixed-duration paired RMS calibration of uncorrected
// EQ output; gain application is explicit, never a programme-following AGC.
class EQAutoGain {
public:
    static constexpr unsigned maxDelay=20992,maxBlock=2048;
    enum class Status { idle, measuring, complete, invalid };
    struct Result {std::uint64_t token=0;Status status=Status::idle;double db=0,seconds=0;bool limited=false;};
    bool prepare(double sr,unsigned channels,unsigned latency) noexcept {
        width=0;reset(0);current=target=1.;lastDb=step=0.;remaining=0;
        if(!std::isfinite(sr)||sr<8000||sr>384000||(channels!=1&&channels!=2)||latency>maxDelay)return false;
        rate=sr;width=channels;delay=latency;needed=std::uint64_t(std::ceil(3*rate));ramp=unsigned(std::ceil(.05*rate));return true;
    }
    void reset(std::uint64_t token) noexcept {
        adopted=token;result={token,Status::idle,0,0,false};pos=warm=pending=validStart=0;count=0;inSum=outSum=0;
    }
    void before(float* const* p,int ch,int n,std::uint64_t token,bool eligible) noexcept {
        pending=0;
        if(token!=adopted){reset(token);if(token&1u)result.status=Status::measuring;}
        if(result.status!=Status::measuring)return;
        if(!eligible||!valid(p,ch,n)){result.status=Status::invalid;return;}
        validStart=std::min(unsigned(n),delay-warm);
        for(int i=0;i<n;++i){
            double e=0;for(unsigned c=0;c<width;++c){const double x=p[c][i];if(!std::isfinite(x)||std::abs(x)>1e6){result.status=Status::invalid;return;}e+=x*x/width;}
            aligned[unsigned(i)]=delay?(warm==delay?history[pos]:0.):e;
            if(delay){history[pos]=e;if(++pos==delay)pos=0;if(warm<delay)++warm;}
        }
        pending=unsigned(n);
    }
    void after(float* const* p,int ch,int n,double requestedDb) noexcept {
        if(!valid(p,ch,n)){if(result.status==Status::measuring)result.status=Status::invalid;pending=0;return;}
        if(result.status==Status::measuring){
            if(pending!=unsigned(n))result.status=Status::invalid;
            else for(unsigned i=validStart;i<pending&&count<needed;++i){
                double e=0;for(unsigned c=0;c<width;++c){const double x=p[c][i];if(!std::isfinite(x)||std::abs(x)>1e6){result.status=Status::invalid;break;}e+=x*x/width;}
                if(result.status==Status::invalid)break;
                inSum+=aligned[i];outSum+=e;++count;
            }
            result.seconds=double(count)/rate;
            if(result.status==Status::measuring&&count==needed){
                if(inSum/count<1e-8||outSum/count<1e-8)result.status=Status::invalid;
                else {const double db=10*std::log10(inSum/outSum);result.db=std::clamp(db,-12.,12.);result.limited=result.db!=db;result.status=Status::complete;}
            }
        }
        pending=0;
        const double db=std::isfinite(requestedDb)?std::clamp(requestedDb,-12.,12.):0.;
        if(db!=lastDb){lastDb=db;target=std::pow(10.,db/20.);remaining=ramp;step=(target-current)/ramp;}
        if(!remaining&&current==1.)return;
        for(int i=0;i<n;++i){if(remaining){current+=step;if(!--remaining)current=target;}
            if(current!=1.)for(unsigned c=0;c<width;++c)p[c][i]=float(double(p[c][i])*current);}
    }
    const Result& read() const noexcept{return result;}
    double gain() const noexcept{return current;}
private:
    bool valid(float* const* p,int ch,int n)const noexcept{return width&&ch==int(width)&&n>0&&n<=int(maxBlock)&&p&&p[0]&&(width==1||(p[1]&&p[0]!=p[1]));}
    std::array<double,maxDelay> history{};std::array<double,maxBlock> aligned{};
    unsigned width=0,delay=0,pos=0,warm=0,pending=0,validStart=0,ramp=1,remaining=0;
    std::uint64_t adopted=0,count=0,needed=0;double rate=1,inSum=0,outSum=0,current=1,target=1,step=0,lastDb=0;
    Result result{};
};
}
