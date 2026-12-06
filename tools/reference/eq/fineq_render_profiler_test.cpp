#include "Source/GUI/Modules/FineQRenderProfiler.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b)std::abort();}
int main(){
 TimingWindow w;ck(w.summary().count==0);
 w.add(-1.);w.add(std::numeric_limits<double>::quiet_NaN());ck(w.summary().count==0);
 for(int i=1;i<=100;++i)w.add(i);
 auto s=w.summary();ck(s.count==100&&s.meanMs==50.5&&s.p95Ms==95&&s.p99Ms==99&&s.maxMs==100&&s.overBudget==84);
 for(unsigned i=0;i<TimingWindow::capacity;++i)w.add(5.);
 s=w.summary();ck(s.count==240&&s.meanMs==5&&s.p95Ms==5&&s.overBudget==0);
 RenderProfiler p;{auto scope=p.painting();}p.grid(true);ck(p.stats().paint.count==0&&p.stats().gridHits==0);
 {auto scope=p.spectralDrawing();}p.spectralPath(false);p.effectivePath(true);
 ck(p.stats().spectralDraw.count==0&&p.stats().spectralMisses==0&&p.stats().effectiveHits==0);
 p.enable(true);{auto scope=p.painting();}{auto scope=p.refreshing();}p.grid(true);p.grid(false);p.path(true);p.path(false);
 auto r=p.stats();ck(r.paint.count==1&&r.refresh.count==1&&r.interval.count==0&&r.gridHits==1&&r.gridMisses==1&&r.pathHits==1&&r.pathMisses==1);
 {auto scope=p.bandDrawing();}{auto scope=p.spectralDrawing();}{auto scope=p.effectiveDrawing();}{auto scope=p.spectrumDrawing();}
 p.spectralPath(true);p.spectralPath(false);p.effectivePath(true);p.effectivePath(false);p.effectivePath(true);
 r=p.stats();ck(r.bandDraw.count==1&&r.spectralDraw.count==1&&r.effectiveDraw.count==1&&r.spectrumDraw.count==1);
 ck(r.spectralHits==1&&r.spectralMisses==1&&r.effectiveHits==2&&r.effectiveMisses==1);
 for(unsigned i=0;i<300;++i){auto scope=p.bandDrawing();}
 ck(p.stats().bandDraw.count==TimingWindow::capacity&&p.stats().spectralDraw.count==1);
 p.breakCadence();{auto scope=p.painting();}ck(p.stats().interval.count==0);
 p.enable(false);ck(p.stats().paint.count==0&&p.stats().pathHits==0);
 r=p.stats();ck(r.bandDraw.count==0&&r.spectralDraw.count==0&&r.effectiveDraw.count==0&&r.spectrumDraw.count==0&&r.spectralHits==0&&r.spectralMisses==0&&r.effectiveHits==0&&r.effectiveMisses==0);
 p.enable(true);
 {auto scope=p.paintPhases();scope.next(PaintPhase::programme);scope.next(PaintPhase::curves);
  scope.next(PaintPhase::nodes);scope.next(PaintPhase::labels);}
 {auto scope=p.paintPhases();scope.next(PaintPhase::labels);scope.next(PaintPhase::programme);}
 {auto scope=p.paintPhases();}
 p.curvePath(true);p.curvePath(false);p.curvePath(true);
 r=p.stats();ck(r.curveHits==2&&r.curveMisses==1);
 for(const auto& phase:r.phases)ck(phase.count==3&&phase.meanMs>=0.&&std::isfinite(phase.meanMs));
 p.enable(false);{auto scope=p.paintPhases();scope.next(PaintPhase::labels);}p.curvePath(true);
 r=p.stats();ck(r.curveHits==0&&r.curveMisses==0);
 for(const auto& phase:r.phases)ck(phase.count==0);
 p.enable(true);{auto scope=p.paintPhases();}
 r=p.stats();ck(r.phases[0].count==1);
 for(unsigned i=1;i<paintPhaseCount;++i)ck(r.phases[i].count==1&&r.phases[i].meanMs==0.);
 p.enable(false);
 {auto scope=p.nodeShapes();}{auto scope=p.nodeText();}p.nodeGeometryPath(true);p.textLayout(false);
 r=p.stats();ck(r.nodeShapeDraw.count==0&&r.nodeTextDraw.count==0&&r.nodeGeometryHits==0&&r.textMisses==0);
 p.enable(true);
 {auto scope=p.nodeShapes();}{auto scope=p.nodeText();}
 p.nodeGeometryPath(true);p.nodeGeometryPath(false);p.textLayout(true);p.textLayout(true);p.textLayout(false);
 r=p.stats();ck(r.nodeShapeDraw.count==1&&r.nodeTextDraw.count==1);
 ck(r.nodeGeometryHits==1&&r.nodeGeometryMisses==1&&r.textHits==2&&r.textMisses==1);
 p.enable(false);r=p.stats();ck(r.nodeShapeDraw.count==0&&r.nodeTextDraw.count==0&&r.nodeGeometryHits==0&&r.nodeGeometryMisses==0&&r.textHits==0&&r.textMisses==0);
 std::cout<<checks<<" render profiler checks passed\n";
}
