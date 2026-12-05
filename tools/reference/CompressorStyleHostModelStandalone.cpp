#include "Source/GUI/Modules/CompressorTransferModel.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>
using namespace synthcat::dynamics;
using synthcat::gui::CompressorTransferModel;
namespace {
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
void near(double a,double b,double tol=1.e-10){ck(std::isfinite(a)&&std::abs(a-b)<=tol);}
double reference(double x,double threshold,double ratio,double knee,int style){
    const double d=x-threshold;
    double over=std::max(0.,d);
    if(knee>0.&&std::abs(d)<knee/2.)over=(d+knee/2.)*(d+knee/2.)/(2.*knee);
    const double a=over*(1.-1./ratio);
    return style==2?-a*(a+3.)/(a+6.):style==4?-a*a/(a+8.):-a;
}
}
int main(){
    const std::array<std::string_view,5> labels{"Digital","VCA","Opto","FET","Vari-Mu"};
    for(int i=0;i<5;++i){ck(static_cast<int>(compressorStyleFromChoice(i))==i);ck(compressorStyleNames[i]==labels[i]);}
    for(int i=-1000;i<=1000;++i){const double x=i*.01;ck(static_cast<int>(compressorStyleFromChoice(x))==std::clamp(int(std::round(x)),0,4));}
    for(double x:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()})ck(compressorStyleFromChoice(x)==CompressorStyle::Digital);
    ck(compressorStyleFromChoice(1.e300)==CompressorStyle::VariMu);ck(compressorStyleFromChoice(-1.e300)==CompressorStyle::Digital);
    CompressorTransferModel preview;
    for(int style=0;style<5;++style)for(double th:{-80.,-24.,0.})for(double ratio:{1.,2.,4.,40.})for(double knee:{0.,6.,24.})for(double makeup:{-24.,0.,6.,24.})for(double mix:{0.,.25,.5,1.}){
        const CompressorSettings s{th,ratio,knee,10.,100.,0.,compressorStyleFromChoice(style)};
        CompressorCore dsp;dsp.configure(48000.,s);preview.configure(s,makeup,mix);
        for(double x:{-240.,-80.,-48.,-30.,-24.,-18.,-12.,0.,24.,120.}){
            const double gr=reference(x,th,ratio,knee,style);
            const auto v=preview.at(x);
            near(v.wetDb,x+gr);near(v.wetDb,x+dsp.targetGainDb(x));
            near(v.mixedDb,x+20.*std::log10(1.-mix+mix*std::pow(10.,(gr+makeup)/20.)));
            if(mix==0.)ck(v.mixedDb==x);
        }
    }
    std::cout<<checks<<" checks passed\n";
}
