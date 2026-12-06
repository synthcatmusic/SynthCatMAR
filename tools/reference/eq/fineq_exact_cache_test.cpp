#include "Source/GUI/Modules/FineQExactCache.h"
#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <string>
#include <tuple>
using synthcat::gui::fineq::ExactRenderCache;
unsigned checks=0;
void check(bool ok){++checks;if(!ok)std::abort();}
int main(){
    using Key=std::tuple<std::string,float,float,int,bool>;
    ExactRenderCache<Key,unsigned> cache;
    std::mt19937 rng(8143);
    Key k{"1",16.f,16.f,0,false},last{};
    bool valid=false;
    unsigned builds=0;
    for(unsigned i=0;i<100000;++i){
        switch(rng()%9){
            case 0:std::get<0>(k)=std::to_string(rng()%24+1);break;
            case 1:std::get<1>(k)=float(rng()%1000);break;
            case 2:std::get<2>(k)=float(rng()%30);break;
            case 3:std::get<3>(k)=int(rng()%4);break;
            case 4:std::get<4>(k)=!std::get<4>(k);break;
            case 5:cache.invalidate();valid=false;break;
            default:break;
        }
        const bool expected=valid&&last==k;
        const auto before=builds;
        check(cache.update(k,[&]{return ++builds;})==expected);
        check(builds==before+unsigned(!expected));
        check(cache.get()==builds);
        last=k;valid=true;
    }
    ExactRenderCache<std::array<float,3>,int> nodes[2];
    std::array<float,3> n{1000.f,-3.f,0.f};
    check(!nodes[0].update(n,[]{return 1;}));
    check(!nodes[1].update(n,[]{return 2;}));
    check(nodes[0].update(n,[]{return 3;}));
    check(nodes[0].get()==1&&nodes[1].get()==2);
    n[1]=std::numeric_limits<float>::quiet_NaN();
    check(!nodes[0].update(n,[]{return 4;}));
    check(!nodes[0].update(n,[]{return 5;}));
    check(nodes[0].get()==5);
    std::cout<<checks<<" exact-cache checks passed\n";
}
