#include "Source/GUI/Modules/FineQSpectralRibbon.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
using synthcat::gui::fineq::SpectralRibbon;
namespace {
unsigned long long checks=0;
void check(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
struct Point {float x,y;};
double cross(Point a,Point b){return double(a.x)*b.y-double(b.x)*a.y;}
double area(const std::vector<Point>& p){double s=0;for(std::size_t i=0;i<p.size();++i)s+=cross(p[i],p[(i+1)%p.size()]);return s*.5;}
}
int main(){
    SpectralRibbon<2> bad;check(!bad.usable());check(bad.append(0,0,1));check(!bad.usable());check(!bad.append(-1,0,1));check(!bad.append(1,0,1));check(!bad.usable());
    SpectralRibbon<2> reversed;check(!reversed.append(0,2,1));
    SpectralRibbon<2> nonfinite;check(!nonfinite.append(std::numeric_limits<float>::infinity(),0,1));
    SpectralRibbon<2> full;check(full.append(0,0,1));check(full.append(1,0,1));check(full.usable());check(!full.append(2,0,1));check(!full.usable());
    std::mt19937 rng(814);
    for(unsigned n:{2u,3u,17u,128u,513u,2049u,4098u})for(unsigned scenario=0;scenario<40;++scenario){
        SpectralRibbon<4098> r;std::vector<Point> base,cut,perimeter,trace;
        float x=0.f;double reference=0.;
        for(unsigned i=0;i<n;++i){
            // Deliberately include repeated x, clipped plateaux, zero depth,
            // large jumps and rapidly alternating thickness.
            x+=float(rng()%5)*.125f;
            const float top=std::clamp(float(int(rng()%2001)-500)*.5f,0.f,400.f);
            const float bottom=std::clamp(top+float((i+scenario)%3? rng()%501:0)*.5f,0.f,400.f);
            base.push_back({x,top});cut.push_back({x,bottom});check(r.append(x,top,bottom));
            if(i)reference+=double(x-base[i-1].x)*.5*(double(bottom-top)+double(cut[i-1].y-base[i-1].y));
        }
        check(r.size()==n&&r.usable());
        check(r.visitFill([&](float px,float y,bool first){check(first==perimeter.empty());perimeter.push_back({px,y});}));
        check(r.visitTrace([&](float px,float y,bool first){check(first==trace.empty());trace.push_back({px,y});}));
        check(perimeter.size()==2*n&&trace.size()==n);
        for(unsigned i=0;i<n;++i){check(perimeter[i].x==base[i].x&&perimeter[i].y==base[i].y);check(perimeter[2*n-1-i].x==cut[i].x&&perimeter[2*n-1-i].y==cut[i].y);check(trace[i].x==cut[i].x&&trace[i].y==cut[i].y);}
        check(std::abs(area(perimeter)-reference)<1.e-7);
    }
    std::cout<<checks<<" checks passed\n";
}
