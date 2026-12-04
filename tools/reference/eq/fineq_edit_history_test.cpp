#include "Source/GUI/Modules/FineQEditHistory.h"
#include "Source/DSP/EQ/AutomaticEQHostControls.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
using namespace synthcat::eq;
struct State {AutomaticHostControls controls;float bypass=0;};
struct Equal {bool operator()(const State& a,const State& b)const noexcept{return a.controls==b.controls&&a.bypass==b.bypass;}};
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 EditHistory<State,Equal,3> h;State a,b,c,d,e;
 b.controls.fixed.base.bands[0][gain]=3.f;
 c=b;c.controls.fixed.base.bands[1][gain]=-4.f;c.controls.fixed.nodeModes[2]=1.f;
 d=c;d.bypass=1.f;e=d;e.controls.fixed.base.bands[0][gain]=6.f;
 State live=a;unsigned calls=0;
 auto apply=[&](const State& target,const State& expected){++calls;ck(Equal{}(live,expected));live=target;return true;};
 auto reject=[&](const State&,const State&){++calls;return false;};
 ck(!h.canUndo()&&!h.canRedo()&&h.size()==0);
 ck(h.replay(false,live,apply)==HistoryResult::empty&&calls==0);
 ck(!h.record(a,a));ck(h.record(a,b));live=b;ck(h.record(b,c));live=c;
 ck(h.replay(false,live,reject)==HistoryResult::rejected&&h.canUndo()&&!h.canRedo()&&Equal{}(live,c));
 ck(h.replay(false,live,apply)==HistoryResult::applied&&Equal{}(live,b)&&h.canRedo());
 ck(!h.record(b,b)&&h.canRedo());
 ck(h.replay(true,live,apply)==HistoryResult::applied&&Equal{}(live,c));
 ck(h.replay(false,live,apply)==HistoryResult::applied);ck(h.record(b,d));live=d;ck(!h.canRedo());
 ck(h.record(d,e));live=e;State f=e;f.bypass=0;ck(h.record(e,f));live=f;ck(h.size()==3);
 for(int i=0;i<3;++i)ck(h.replay(false,live,apply)==HistoryResult::applied);
 ck(Equal{}(live,b)&&!h.canUndo()&&h.canRedo());
 live=a;auto n=calls;ck(h.replay(true,live,apply)==HistoryResult::stale&&calls==n&&h.size()==0);
 ck(h.record(a,b));ck(h.record(c,d)&&h.size()==1);live=d;
 ck(h.replay(false,live,apply)==HistoryResult::applied&&Equal{}(live,c));
 h.clear();ck(!h.canUndo()&&!h.canRedo());
 std::cout<<checks<<" checks passed\n";
}
