#include "Source/GUI/Modules/FineQRenderProfiler.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat::gui::fineq;
void ck(bool b){if(!b)std::abort();}
int main(){
 TimingWindow w;ck(w.summary().count==0);
 w.add(-1.);w.add(std::numeric_limits<double>::quiet_NaN());ck(w.summary().count==0);
 for(int i=1;i<=100;++i)w.add(i);
 auto s=w.summary();ck(s.count==100&&s.meanMs==50.5&&s.p95Ms==95&&s.p99Ms==99&&s.maxMs==100&&s.overBudget==84);
 for(unsigned i=0;i<TimingWindow::capacity;++i)w.add(5.);
 s=w.summary();ck(s.count==240&&s.meanMs==5&&s.p95Ms==5&&s.overBudget==0);
 RenderProfiler p;{auto scope=p.painting();}p.grid(true);ck(p.stats().paint.count==0&&p.stats().gridHits==0);
 p.enable(true);{auto scope=p.painting();}{auto scope=p.refreshing();}p.grid(true);p.grid(false);p.path(true);p.path(false);
 auto r=p.stats();ck(r.paint.count==1&&r.refresh.count==1&&r.interval.count==0&&r.gridHits==1&&r.gridMisses==1&&r.pathHits==1&&r.pathMisses==1);
 p.breakCadence();{auto scope=p.painting();}ck(p.stats().interval.count==0);
 p.enable(false);ck(p.stats().paint.count==0&&p.stats().pathHits==0);
 std::cout<<"render profiler checks passed\n";
}
