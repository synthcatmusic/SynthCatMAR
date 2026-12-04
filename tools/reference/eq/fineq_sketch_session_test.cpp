#include "Source/GUI/Modules/FineQSketchSession.h"
#include <chrono>
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 Viewport view;SketchStroke s;
 ck(!s.begin(view,7.,.1,.5));ck(!s.begin(view,12.,NAN,.5));ck(!s.append(.5,.2));
 ck(s.begin(view,12.,.25,.5));ck(s.append(.5,.25));ck(s.append(.75,.5));ck(s.finish()&&!s.drawing());
 for(std::size_t i=0;i<161;++i){double want=i<40||i>120?0.:6.*(1.-std::abs(double(i)-80.)/40.);ck(std::abs(s.curve()[i]-want)<1.e-10);}
 ck(!s.append(.5,.2));ck(s.begin(view,6.,.75,.5));ck(s.append(.25,0.));ck(s.append(.5,1.));ck(s.finish());
 ck(s.curve()[40]==6.&&s.curve()[80]==-6.&&s.curve()[120]==0.);ck(s.curve()[60]==0.);
 ck(s.begin(view,30.,.5,.5));ck(s.append(.5,0.));ck(!s.finish());ck(s.curve()==SketchFit::Curve{});
 ck(view.zoom(.5,2.));ck(s.begin(view,3.,0.,.5));ck(s.append(1.,0.));ck(s.finish());
 ck(s.curve()[40]==0.&&s.curve()[80]==1.5&&s.curve()[120]==3.&&s.curve()[121]==0.);
 ck(s.begin(view,3.,.5,.5));ck(!s.append(INFINITY,0.));ck(s.append(2.,-1.));ck(s.finish()&&s.curve()[120]==3.);
 SketchFit::Curve target{},zero{};ck(sketchBell(48000.,{1000.,-6.,2.},target));
 SketchWorker w;SketchWorker::Completion c;
 auto wait=[&]{const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(std::chrono::steady_clock::now()<deadline){if(w.read(c))return true;std::this_thread::sleep_for(std::chrono::milliseconds(1));}return false;};
 auto first=w.submit(target,48000.);auto latest=w.submit(zero,48000.);ck(latest>first);ck(wait()&&c.ticket==latest&&c.fit.valid&&c.fit.count==0);ck(!w.read(c));
 w.submit(target,48000.);w.cancel();ck(!w.read(c));latest=w.submit(target,48000.);ck(wait()&&c.ticket==latest&&c.fit.valid&&c.fit.count>0&&c.fit.rms<.35);
 auto fit=c.fit;latest=w.submit(target,0.);ck(wait()&&c.ticket==latest&&!c.fit.valid);
 State base;SketchEdit e;ck(sketchBudget(base)==8);base.base.bands[0][synthcat::eq::gain]=2.f;
 for(unsigned channels:{1u,2u}){
    ck(proposeSketch(base,fit,48000.,channels,e)==Result::ok&&e.valid&&e.added.count()==fit.count&&!e.added[0]);
    auto untouched=e.after;for(unsigned i=0;i<noSlot;++i)if(e.added[i]){const auto& b=e.after.base.bands[i];ck(b[synthcat::eq::enabled]==1.f&&b[synthcat::eq::shape]==0.f&&b[synthcat::eq::dynamic]==0.f&&b[synthcat::eq::placement]==0.f);untouched.base.bands[i]=base.base.bands[i];}
    ck(sameState(untouched,base));auto live=base;ck(commitSketch(live,e)==Result::ok);ck(commitSketch(live,e)==Result::stale);
 }
 auto full=base;for(auto& b:full.base.bands)b[synthcat::eq::enabled]=1.f;ck(sketchBudget(full)==0);ck(proposeSketch(full,fit,48000.,2,e)==Result::full&&!e.valid);
 auto analog=base;analog.base.phase=1.f;ck(proposeSketch(analog,fit,48000.,2,e)==Result::unsupported&&!e.valid);
 auto bad=fit;bad.bands[0].q=NAN;ck(proposeSketch(base,bad,48000.,2,e)==Result::invalid&&!e.valid);ck(commitSketch(base,e)==Result::invalid);
 ck(proposeSketch(base,fit,0.,2,e)==Result::invalid&&!e.valid);
 auto neutral=fitSketch(zero,48000.);ck(proposeSketch(base,neutral,48000.,2,e)==Result::ok&&e.valid&&e.added.none()&&sameState(e.before,e.after));
 std::cout<<checks<<" checks passed\n";
}
