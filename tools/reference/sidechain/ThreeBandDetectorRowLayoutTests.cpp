#include "Source/GUI/Modules/ThreeBandDetectorRowLayout.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using synthcat::gui::ThreeBandDetectorRowLayout;
int main(){
    unsigned checks=0;
    const auto expect=[&](bool ok){++checks;if(!ok){std::cerr<<"Failure at check "<<checks<<'\n';std::exit(1);}};
    for(int w=-100;w<=4096;++w){
        const auto a=ThreeBandDetectorRowLayout::widths(w);
        const int limit=std::clamp(w,0,400);
        int offset=0;
        for(int i=0;i<4;++i){
            expect(a[i]>=0);expect(offset+a[i]<=limit);offset+=a[i];
        }
        expect(offset==limit);
        if(w>=360){expect(a[0]>=94);expect(a[1]>=121);expect(a[2]>=72);expect(a[3]>=72);}
        if(w>=400)expect(a==std::array<int,4>{105,135,80,80});
    }
    expect(ThreeBandDetectorRowLayout::widths(std::numeric_limits<int>::max())==std::array<int,4>{105,135,80,80});
    expect(ThreeBandDetectorRowLayout::widths(std::numeric_limits<int>::min())==std::array<int,4>{0,0,0,0});
    std::cout<<checks<<" checks passed\n";
}
