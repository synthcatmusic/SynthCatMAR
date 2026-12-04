#include "Source/GUI/Modules/FineQSpectralTrace.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui;
using namespace synthcat::gui::fineq;
unsigned long long checks=0;
void ck(bool b,const char* why){++checks;if(!b){std::cerr<<"failed "<<checks<<" "<<why<<'\n';std::exit(1);}}
int main(){
 for(double fs:{44100.,48000.,96000.,192000.,384000.})for(unsigned bins:{513u,1025u,2049u,4097u}){
    std::array<float,4097> cut{};std::array<float,321> base{};
    for(unsigned k=0;k<bins;++k)cut[k]=k%5==2?25.f:float(k%3)*.1f;
    for(unsigned i=0;i<base.size();++i)base[i]=float(i)*.07f-10.f;
    const EQGraphScale scale(fs);const double step=fs/(2.*(bins-1));
    for(double anchor:{0.,.2,.5,.8,1.})for(double zoom:{1.,2.,4.,8.}){
        Viewport v;ck(v.zoom(anchor,zoom),"zoom");unsigned count=0;double prev=-1.;
        const auto lo=scale.frequency(v.start()),hi=scale.frequency(v.end());
        unsigned expected=2;for(unsigned k=1;k<bins;++k)if(k*step>lo&&k*step<hi)++expected;
        ck(visitSpectralTrace(cut,bins,fs,base,v,[&](double x,double b,double actual){
            ck(x>=0.&&x<=1.&&x>=prev,"monotonic trace");if(!count)ck(x==0.,"left edge");prev=x;++count;
            const double hz=scale.frequency(v.toFull(x));const double k=std::clamp(hz/step,0.,double(bins-1));const auto i=std::min(bins-2,unsigned(k));
            const double ref=double(cut[i])+(k-i)*(double(cut[i+1])-cut[i]);ck(std::abs(b-actual-ref)<1.e-8,"Hz interpolation preserves cut");
            ck(actual<=b,"attenuation only");const double idx=v.toFull(x)*320;const auto j=std::min(319u,unsigned(idx));ck(std::abs(b-(double(base[j])+(idx-j)*(double(base[j+1])-base[j])))<1.e-8,"log base interpolation");
        }),"visit");ck(prev==1.&&count==expected,"all visible bins retained");
    }
 }
 std::array<float,4> a{0.f,1.f,2.f,3.f};std::array<float,2> base{};unsigned visits=0;auto f=[&](double,double,double){++visits;};
 ck(!visitSpectralTrace(a,5,48000.,base,Viewport{},f)&&visits==0,"bounds");a[1]=-1.f;ck(!visitSpectralTrace(a,4,48000.,base,Viewport{},f)&&visits==0,"negative cut");
 std::cout<<checks<<" checks passed\n";
}
