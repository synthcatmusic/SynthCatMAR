#include "DSP/Dynamics/ThreeBandDetectorSources.h"
#include <iostream>
#include <random>
#include <limits>
#include <cstdlib>
using D=synthcat::dynamics::ThreeBandDetectorSources;
unsigned long long checks=0;
void check(bool b){++checks;if(!b){std::cerr<<"failure at "<<checks<<'\n';std::abort();}}
double m(double x){return std::isfinite(x)?std::min(std::abs(x),1e6):0.;}
int main(){
 std::mt19937_64 rng(20261202);std::uniform_real_distribution<double> sig(-2.,2.);
 for(double fs:{8000.,44100.,48000.,88200.,96000.,176400.,192000.,384000.}){
  D d;d.prepare(fs);const int n=std::lround(.020*fs);D::Sources targets{};
  struct Ref{int target=0,age=0;std::array<long double,3> w{1,0,0},start=w;};std::array<Ref,3> ref{};for(auto& r:ref)r.age=n;
  for(int i=0;i<100000;++i){
   for(int k=0;k<3;++k)if(i%(113+34*k)==0){int t=rng()%4;targets[k]=static_cast<D::Source>(t);t=t<3?t:0;auto& r=ref[k];if(t!=r.target){r.start=r.w;r.target=t;r.age=0;}}
   d.setTargets(targets);D::Bands local{};D::Key pre{},ext{};pre.available=i%13!=0;ext.available=i%17!=0;
   for(int k=0;k<3;++k)for(int c=0;c<2;++c){local[k][c]=sig(rng);pre.bands[k][c]=sig(rng);ext.bands[k][c]=i%23==0?0.:sig(rng);if(i%179==0)local[k][c]=std::numeric_limits<double>::quiet_NaN();if(i%181==0)ext.bands[k][c]=std::numeric_limits<double>::infinity();if(i%191==0)pre.bands[k][c]=2e9;}
   auto out=d.next(local,pre,ext);
   for(int k=0;k<3;++k){auto& r=ref[k];if(r.age<n){++r.age;long double t=static_cast<long double>(r.age)/n;for(int j=0;j<3;++j)r.w[j]=(1-t)*r.start[j]+(j==r.target?t:0);}
    for(int c=0;c<2;++c){double l=m(local[k][c]),p=pre.available?m(pre.bands[k][c]):l,e=ext.available?m(ext.bands[k][c]):l;long double expected=r.w[0]*l+r.w[1]*p+r.w[2]*e;check(std::abs(m(out[k][c])-expected)<2e-9);}}
  }
  D::Bands l{{{{-.1,.2}},{{-.3,.4}},{{-.5,.6}}}};D::Key p{},e{};p.available=true;e.available=true; p.bands={{{{.7,.8}},{{.9,1.}},{{1.1,1.2}}}};
  d.reset({D::Source::internal,D::Source::pre,D::Source::external});auto a=d.next(l,p,e);check(a[0]==l[0]);check(a[1]==p.bands[1]);check(a[2]==e.bands[2]);e.available=false;a=d.next(l,p,e);check(a[2][0]==.5&&a[2][1]==.6);
  d.setTargets({D::Source::external,D::Source::pre,D::Source::internal});e.available=true;for(int i=0;i<n;++i)a=d.next(l,p,e);check(a[0]==e.bands[0]);check(a[1]==p.bands[1]);check(a[2]==l[2]);
 }
 std::cout<<checks<<" checks passed\n";
}
