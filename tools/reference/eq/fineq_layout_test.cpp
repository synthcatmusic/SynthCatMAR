#include "Source/GUI/Modules/FineQLayout.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
int main(){
 unsigned checks=0;auto ck=[&](bool v){++checks;if(!v){std::cerr<<"failed "<<checks<<'\n';std::exit(1);}};
 auto inside=[](LayoutRect r,int w,int h){return r.x>=0&&r.y>=0&&r.w>=0&&r.h>=0&&r.right()<=w&&r.bottom()<=h;};
 auto overlap=[](LayoutRect a,LayoutRect b){return !a.empty()&&!b.empty()&&a.x<b.right()&&b.x<a.right()&&a.y<b.bottom()&&b.y<a.bottom();};
 for(int w=0;w<=1600;w+=7)for(int h=0;h<=900;h+=11){
    const auto closed=graphFirstLayout(w,h,false),open=graphFirstLayout(w,h,true);
    for(auto l:{closed,open}){
        const LayoutRect rows[]{l.header,l.presets,l.tools,l.advanced,l.footer,l.bandSelect,l.bandValues,l.graph,l.inspector};
        for(unsigned i=0;i<9;++i){ck(inside(rows[i],w,h));for(unsigned j=i+1;j<9;++j)ck(!overlap(rows[i],rows[j]));}
    }
    ck(closed.inspector.empty());ck(closed.graph.w>=open.graph.w);ck(closed.graph.h==open.graph.h);
 }
 // Actual SMT content dimensions for supported editor sizes.
 for(auto size:{std::pair<int,int>{556,398},{636,415},{1020,600}}){
    const auto closed=graphFirstLayout(size.first,size.second,false),open=graphFirstLayout(size.first,size.second,true);
    ck(closed.graph.w>open.graph.w&&closed.graph.h>=150);ck(closed.graph.w>=size.first-84);ck(open.inspector.w>0&&open.inspector.h>0);
    ck(closed.advanced.w==88&&closed.bandValues.h==28&&closed.footer.h==35);
 }
 std::cout<<checks<<" checks passed\n";
}
