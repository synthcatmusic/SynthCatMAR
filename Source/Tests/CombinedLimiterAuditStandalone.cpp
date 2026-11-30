#include "../DSP/Limiter/GuardedLimiterEngine.h"
#include <vector>
#include <iostream>
#include <iomanip>
#include <chrono>
#include <limits>
#include <cstdint>
using namespace synthcat::dsp;
using Sample=std::array<float,2>;
constexpr double pi=3.1415926535897932384626433832795;
std::uint64_t checks=0,failures=0;
void check(bool v,const char* s){++checks;if(!v){++failures;if(failures<=12)std::cerr<<s<<'\n';}}
// Independent direct causal convolution, coefficients generated with standard
// library Bessel function (not the engine's kernel or history implementation).
template<unsigned F,unsigned H> auto coefficients(double beta){
    std::array<std::array<double,2*H>,F-1> c{};
    for(unsigned p=1;p<F;++p){double sum=0;for(unsigned i=0;i<2*H;++i){
        double t=double(H)-1-i+double(p)/F,r=t/H;
        c[p-1][i]=std::sin(pi*t)/(pi*t)*std::cyl_bessel_i(0.,beta*std::sqrt(std::max(0.,1-r*r)))/std::cyl_bessel_i(0.,beta);
        sum+=c[p-1][i];}for(auto& v:c[p-1])v/=sum;}
    return c;
}
const auto a=coefficients<2,256>(3.);const auto b=coefficients<4,16>(8.);
double read(const std::vector<double>& x,int i){return i>=0&&size_t(i)<x.size()?x[i]:0.;}
std::vector<double> direct(const std::vector<double>& x){
    const int n=int(x.size())+528;
    std::vector<double> up(2*n),peak(n);
    for(int t=0;t<n;++t){up[2*t]=read(x,t-256);double z=0;for(int i=0;i<512;++i)z+=a[0][i]*read(x,t-511+i);up[2*t+1]=z;}
    for(int t=0;t<n;++t)for(int k=0;k<2;++k){const int j=2*t+k;peak[t]=std::max(peak[t],std::abs(read(up,j-16)));for(int p=0;p<3;++p){double z=0;for(int i=0;i<32;++i)z+=b[p][i]*read(up,j-31+i);peak[t]=std::max(peak[t],std::abs(z));}}
    return peak;
}
constexpr unsigned N=8193;
float ceiling(unsigned i){i=std::min(i,N-1);return i<400?.8912509f:i%1031<203?.06309573f:i%1031<550?.25f:i%1031<803?1.f:.5f;}
double trim(unsigned i){return .0625+.9375*(.5+.5*std::sin(.019*i));}
double look(unsigned i){return i%1013<300?0.:i%1013<600?20.:5.3;}
int main(){
    auto e=std::make_unique<GuardedLimiterEngine>();
    auto primary=std::make_unique<LimiterEngine>();
    double maxRatio=0,maxAudio=0,maxDetectorDiff=0,minOutputEnergy=1e99;
    std::uint64_t outputFrames=0;unsigned configurations=0;
    for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u})for(unsigned mode:{0u,1u,2u}){
        GuardedLimiterEngine::Config c;c.limiter.sampleRate=rate;c.limiter.channels=ch;c.limiter.variableLookahead=true;c.guardBlock=256;
        check(e->prepare(c)&&primary->prepare(c.limiter),"prepare");const unsigned d=e->latencySamples(),l=primary->latencySamples();
        check(d==1304+unsigned(std::llround(rate*.020))&&d==l+1040,"latency");
        std::vector<Sample> x(N);std::array<std::vector<double>,2> y{std::vector<double>(N),std::vector<double>(N)};
        std::uint32_t seed=17;for(unsigned i=0;i<N;++i)for(unsigned j=0;j<ch;++j){seed=1664525u*seed+1013904223u;double r=double(seed>>16)/32768.-1.;x[i][j]=float(mode==0?2.5*r:mode==1?2*std::sin(2*pi*(j?.493:.25)*i+.7*j):i%127==j?3.5*r:.2*r);}
        double energy=0;
        for(unsigned i=0;i<N+d;++i){
            if(i%127==0){double ms=i%254==0?5.:2000.;double link=i%381==0?0.:1.;check(e->setRecovery(ms,link)&&primary->setRecovery(ms,link),"recovery");}
            auto v=i<N?x[i]:Sample{};auto p=primary->process(v[0],v[1],ceiling(i),look(i));auto f=e->process(v[0],v[1],trim(i),ceiling(i),look(i));
            check(f.valid==(i>=d)&&p.valid==(i>=l),"validity");
            if(p.valid){check(p.ceiling==ceiling(i-l),"primary aligned ceiling");if(i-l<N)for(unsigned j=0;j<ch;++j)check(std::abs(x[i-l][j]*p.gain[j])<=p.ceiling+1e-12,"primary scalar cap");}
            if(!f.valid){check(f.audio==Sample{},"startup silence");continue;}
            unsigned n=i-d;check(f.ceiling==ceiling(n),"output aligned ceiling");
            for(unsigned j=0;j<ch;++j){double yy=f.audio[j];y[j][n]=yy;energy+=yy*yy;
                double error=std::abs(yy-x[n][j]*f.totalGain[j]*trim(n+l));maxAudio=std::max(maxAudio,error);
                check(std::isfinite(yy)&&f.totalGain[j]>=0&&f.totalGain[j]<=1&&error<2e-7,"output gain alignment");}
            if(ch==1)check(f.audio[1]==0,"mono unused channel");
        }
        check(energy>0,"nonzero audio");minOutputEnergy=std::min(minOutputEnergy,energy/N/ch);
        for(unsigned j=0;j<ch;++j){auto pp=direct(y[j]);LimiterPeakDetector det;det.prepare();for(unsigned i=0;i<pp.size();++i){
            auto q=det.process(i<N?float(y[j][i]):0.f).truePeak;
            maxDetectorDiff=std::max(maxDetectorDiff,std::abs(pp[i]-q));check(std::abs(pp[i]-q)<2e-12,"independent direct FIR agreement");
            double cap=(i<264?primary->sampleCeiling():ceiling(i-264))*std::pow(10.,-.2/20.);
            maxRatio=std::max(maxRatio,pp[i]/cap);check(pp[i]<=cap,"dynamic output grid ceiling");}}
        ++configurations;outputFrames+=N;
    }
    std::cout<<std::setprecision(15)<<"configs="<<configurations<<" frames="<<outputFrames<<" max_grid_ratio="<<maxRatio<<" dB="<<20*std::log10(maxRatio)<<" max_audio_err="<<maxAudio<<" max_direct_detector_diff="<<maxDetectorDiff<<" min_energy="<<minOutputEnergy<<" bank_bytes="<<sizeof(VariableLookaheadScheduler)<<" engine_bytes="<<sizeof(GuardedLimiterEngine)<<'\n';
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
