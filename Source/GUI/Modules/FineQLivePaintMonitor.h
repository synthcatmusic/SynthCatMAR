#pragma once
#include "FineQRenderProfiler.h"

namespace synthcat::gui::fineq {
// Message-thread-only diagnostic. Times are monotonic milliseconds.
// No allocations, no clock reads inside the accumulator. Windows hold
// the last 240 accepted samples; totals cover the complete capture.
class LivePaintMonitor {
public:
    struct Report {
        TimingSummary paint,interval;
        std::uint64_t totalPaints=0,totalIntervals=0,slowPaints=0,slowIntervals=0;
        double maxPaintMs=0.,maxIntervalMs=0.,cadence=0.;
        bool active=false,recent=false;
    };
    void start() noexcept {*this=LivePaintMonitor{};active=true;}
    void stop() noexcept {active=false;suspend();}
    bool running() const noexcept {return active;}
    void suspend() noexcept {previousValid=false;inPaint=false;}
    bool begin(double now) noexcept {
        if(!active||!std::isfinite(now)||inPaint)return false;
        if(previousValid&&now>=previous){
            const auto dt=now-previous;
            intervals.add(dt);++totalIntervals;slowIntervals+=dt>TimingWindow::budgetMs;
            maxInterval=std::max(maxInterval,dt);
        }
        previous=now;previousValid=true;inPaint=true;return true;
    }
    void end(double now) noexcept {
        if(!inPaint)return;
        inPaint=false;
        if(!active||!std::isfinite(now)||now<previous)return;
        const auto dt=now-previous;
        paints.add(dt);++totalPaints;slowPaints+=dt>TimingWindow::budgetMs;
        maxPaint=std::max(maxPaint,dt);
    }
    Report report(double now) const noexcept {
        Report r;r.paint=paints.summary();r.interval=intervals.summary();
        r.totalPaints=totalPaints;r.totalIntervals=totalIntervals;
        r.slowPaints=slowPaints;r.slowIntervals=slowIntervals;
        r.maxPaintMs=maxPaint;r.maxIntervalMs=maxInterval;r.active=active;
        r.recent=active&&previousValid&&std::isfinite(now)&&now>=previous&&now-previous<=500.;
        if(r.interval.meanMs>0.)r.cadence=1000./r.interval.meanMs;
        return r;
    }
private:
    TimingWindow paints,intervals;
    std::uint64_t totalPaints=0,totalIntervals=0,slowPaints=0,slowIntervals=0;
    double previous=0.,maxPaint=0.,maxInterval=0.;
    bool active=false,previousValid=false,inPaint=false;
};
}
