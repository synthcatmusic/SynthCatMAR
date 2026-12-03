#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <chrono>
#include <iostream>
#include <iomanip>
#include <vector>
using namespace synthcat::eq;
using Clock=std::chrono::steady_clock;
static double us(Clock::time_point a,Clock::time_point b){return std::chrono::duration<double,std::micro>(b-a).count();}
static double pct(std::vector<double> a,double q){std::sort(a.begin(),a.end());return a[static_cast<std::size_t>(q*(a.size()-1))];}
int main(){constexpr unsigned block=64,callbacks=1200;constexpr double fs=96000.;std::cout<<"trial,callback_p50_us,callback_p99_us,callback_max_us,late,callbacks,edit_p50_us,edit_p99_us,edits,bank_revision,checksum\n";for(int trial=0;trial<3;++trial){AutomaticEQHostController c;AutomaticHostControls h;h.budgetChoice=2;h.fixed.base.phase=2;for(unsigned i=0;i<8;++i){auto& b=h.fixed.base.bands[i];b[enabled]=1;b[hz]=100.f*std::pow(1.7f,float(i));b[gain]=i%2?3.f:-3.f;}if(!c.prepare(fs,2,h))return 1;std::vector<double> cb,ed;unsigned late=0;double sum=0;for(unsigned j=0;j<callbacks;++j){if(j%60==0){h.fixed.spectral[1][spCut]=float(j/60+1);auto t=Clock::now();c.observe(h);c.observe(h);ed.push_back(us(t,Clock::now()));if(c.getStatus()!=AutomaticEQHostController::Status::ready)return 2;}float l[block],r[block];for(unsigned i=0;i<block;++i){l[i]=.2f*std::sin(.017*(j*block+i));r[i]=.1f*std::cos(.025*(j*block+i));}float* p[]{l,r};auto t=Clock::now();if(!c.processFloat(p,2,block,[](int,unsigned)noexcept{return KeyPair{};}))return 3;double dt=us(t,Clock::now());cb.push_back(dt);late+=dt>1.e6*block/fs;for(unsigned i=0;i<block;++i)sum+=double(l[i])*l[i]+double(r[i])*r[i];}std::cout<<std::setprecision(12)<<trial<<','<<pct(cb,.5)<<','<<pct(cb,.99)<<','<<*std::max_element(cb.begin(),cb.end())<<','<<late<<','<<callbacks<<','<<pct(ed,.5)<<','<<pct(ed,.99)<<','<<ed.size()<<','<<c.requestedBank().revision<<','<<sum<<'\n';}}
