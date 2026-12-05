#include "Source/GUI/Modules/CompressorGraphEdit.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat::gui::compressorGraph;
int main(){
    unsigned checks=0;
    auto ck=[&](bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}};
    auto near=[&](double a,double b){ck(std::abs(a-b)<1.e-9);};
    for(double w:{80.,140.,320.,640.,1600.})for(double h:{64.,90.,180.,400.}){
        const Geometry g{w,h};ck(g.valid());
        for(double t:{-80.,-40.,-18.,0.})for(double r:{1.,2.,4.,40.})for(double k:{0.,6.,24.}){
            for(auto f:{Field::threshold,Field::ratio,Field::knee}){
                auto p=g.handle(f,t,r,k);ck(p.x>=9.&&p.x<=w-9.&&p.y>=9.&&p.y<=h-9.);
                ck(g.hit(p,t,r,k)==f);
            }
            ck(g.hit({-100.,-100.},t,r,k)==Field::none);
            near(g.drag(Field::threshold,t,0.,0.),t);near(g.drag(Field::ratio,r,0.,0.),r);near(g.drag(Field::knee,k,0.,0.),k);
            near(g.drag(Field::threshold,t,w,0.),0.);near(g.drag(Field::threshold,t,-w,0.),-80.);
            near(g.drag(Field::ratio,r,0.,h),40.);near(g.drag(Field::ratio,r,0.,-h),1.);
            near(g.drag(Field::knee,k,w,0.),0.);near(g.drag(Field::knee,k,-w,0.),24.);
        }
        near(g.drag(Field::threshold,-40.,w/8.,0.),-30.);
        near(g.drag(Field::knee,6.,-w/32.,0.),11.);
        near(g.drag(Field::ratio,2.,0.,(h-46.)*std::log(2.)/std::log(40.)),4.);
        near(g.drag(Field::ratio,2.,0.,std::numeric_limits<double>::quiet_NaN()),2.);
    }
    const Geometry invalid{40.,30.};ck(!invalid.valid());ck(invalid.hit({0.,0.},-18.,2.,6.)==Field::none);near(invalid.drag(Field::threshold,-18.,10.,10.),-18.);
    std::cout<<checks<<" checks passed\n";
}
