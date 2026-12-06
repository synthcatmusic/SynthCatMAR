#include "Source/GUI/Modules/FineQLivePaintMonitor.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using synthcat::gui::fineq::LivePaintMonitor;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"FAIL "<<checks<<"\n";std::abort();}}
int main(){
 LivePaintMonitor m;
 ck(!m.begin(0));m.end(2);ck(m.report(2).totalPaints==0);
 m.start();ck(m.running());ck(!m.begin(std::numeric_limits<double>::quiet_NaN()));
 for(unsigned i=0;i<600;++i){ck(m.begin(i*20.));ck(!m.begin(i*20.+1.));m.end(i*20.+2.);m.end(i*20.+3.);}
 auto r=m.report(11982);
 ck(r.totalPaints==600&&r.totalIntervals==599);
 ck(r.paint.count==240&&r.interval.count==240);
 ck(r.paint.meanMs==2.&&r.interval.meanMs==20.&&r.cadence==50.);
 ck(r.slowPaints==0&&r.slowIntervals==599&&r.recent);
 ck(r.maxPaintMs==2.&&r.maxIntervalMs==20.);
 ck(!m.report(13000).recent);
 m.suspend();ck(!m.report(11990).recent);
 ck(m.begin(50000));m.end(50030);r=m.report(50030);
 ck(r.totalPaints==601&&r.totalIntervals==599&&r.slowPaints==1&&r.maxPaintMs==30.);
 ck(m.begin(50050));m.end(50051);r=m.report(50051);
 ck(r.totalIntervals==600&&r.maxIntervalMs==50.&&r.slowIntervals==600);
 m.stop();ck(!m.running()&&!m.begin(60000));ck(!m.report(60000).recent&&m.report(60000).totalPaints==602);
 m.start();r=m.report(0);ck(r.active&&r.totalPaints==0&&r.interval.count==0&&r.cadence==0.);
 ck(m.begin(0));m.suspend();m.end(10);ck(m.report(10).totalPaints==0);
 ck(m.begin(100));m.end(99);ck(m.report(100).totalPaints==0);
 std::cout<<checks<<" live paint monitor checks passed\n";
}
