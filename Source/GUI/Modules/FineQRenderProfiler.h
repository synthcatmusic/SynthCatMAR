#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
namespace synthcat::gui::fineq {
// Message thread only. Fixed storage; sorting occurs only when queried.
struct TimingSummary {
    std::size_t count=0,overBudget=0;
    double meanMs=0.,p95Ms=0.,p99Ms=0.,maxMs=0.;
};
class TimingWindow {
public:
    static constexpr std::size_t capacity=240;
    static constexpr double budgetMs=1000./60.;
    void add(double ms) noexcept {
        if(!std::isfinite(ms)||ms<0.)return;
        samples[next]=ms;next=(next+1)%capacity;count=std::min(count+1,capacity);
    }
    TimingSummary summary() const noexcept {
        TimingSummary s;s.count=count;if(!count)return s;
        auto sorted=samples;std::sort(sorted.begin(),sorted.begin()+count);
        for(std::size_t i=0;i<count;++i){s.meanMs+=sorted[i];s.overBudget+=sorted[i]>budgetMs;}
        s.meanMs/=double(count);s.maxMs=sorted[count-1];
        s.p95Ms=sorted[(95*count+99)/100-1];s.p99Ms=sorted[(99*count+99)/100-1];return s;
    }
private:
    std::array<double,capacity> samples{};std::size_t next=0,count=0;
};
enum class PaintPhase : unsigned { headerGrid, programme, curves, nodes, labels, count };
inline constexpr auto paintPhaseCount=static_cast<unsigned>(PaintPhase::count);
struct RenderStats {
    TimingSummary paint,refresh,interval,bandDraw,spectralDraw,effectiveDraw,spectrumDraw,nodeShapeDraw,nodeTextDraw;
    std::array<TimingSummary,paintPhaseCount> phases{};
    std::uint64_t curveHits=0,curveMisses=0;
    std::uint64_t nodeGeometryHits=0,nodeGeometryMisses=0,textHits=0,textMisses=0;
    double paintCallsPerSecond=0.;
    std::uint64_t gridHits=0,gridMisses=0,pathHits=0,pathMisses=0;
    std::uint64_t spectralHits=0,spectralMisses=0,effectiveHits=0,effectiveMisses=0;
};
class RenderProfiler {
public:
    using Clock=std::chrono::steady_clock;
    struct Scope {
        TimingWindow* window;Clock::time_point start{};
        explicit Scope(TimingWindow* w) noexcept:window(w){if(window)start=Clock::now();}
        ~Scope(){if(window)window->add(std::chrono::duration<double,std::milli>(Clock::now()-start).count());}
        Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
    };
    // Each phase contributes exactly one sample per paint, including zero
    // for phases skipped on an early return. Message-thread only.
    class PhaseScope {
    public:
        explicit PhaseScope(std::array<TimingWindow,paintPhaseCount>* w) noexcept:windows(w){
            if(windows)start=Clock::now();
        }
        void next(PaintPhase phase) noexcept {
            const auto index=static_cast<unsigned>(phase);
            if(!windows||index<=current||index>=paintPhaseCount)return;
            close();current=index;
        }
        ~PhaseScope(){
            if(!windows)return;
            close();
            for(unsigned i=0;i<paintPhaseCount;++i)(*windows)[i].add(elapsed[i]);
        }
        PhaseScope(const PhaseScope&)=delete;PhaseScope& operator=(const PhaseScope&)=delete;
    private:
        void close() noexcept {
            const auto now=Clock::now();
            elapsed[current]+=std::chrono::duration<double,std::milli>(now-start).count();
            start=now;
        }
        std::array<TimingWindow,paintPhaseCount>* windows;
        std::array<double,paintPhaseCount> elapsed{};
        unsigned current=0;Clock::time_point start{};
    };
    PhaseScope paintPhases() noexcept {return PhaseScope(enabled?&phaseWindows:nullptr);}
    void curvePath(bool hit) noexcept {if(enabled)++(hit?curveHits:curveMisses);}
    Scope nodeShapes() noexcept {return Scope(enabled?&nodeShapeDraw:nullptr);}
    Scope nodeText() noexcept {return Scope(enabled?&nodeTextDraw:nullptr);}
    void nodeGeometryPath(bool hit) noexcept {if(enabled)++(hit?nodeGeometryHits:nodeGeometryMisses);}
    void textLayout(bool hit) noexcept {if(enabled)++(hit?textHits:textMisses);}
    void enable(bool on) noexcept {if(on!=enabled){*this=RenderProfiler{};enabled=on;}}
    void breakCadence() noexcept {hasPrevious=false;}
    Scope painting() noexcept {
        if(enabled){const auto now=Clock::now();if(hasPrevious)interval.add(std::chrono::duration<double,std::milli>(now-previous).count());previous=now;hasPrevious=true;}
        return Scope(enabled?&paint:nullptr);
    }
    Scope refreshing() noexcept {return Scope(enabled?&refresh:nullptr);}
    Scope bandDrawing() noexcept {return Scope(enabled?&bandDraw:nullptr);}
    Scope spectralDrawing() noexcept {return Scope(enabled?&spectralDraw:nullptr);}
    Scope effectiveDrawing() noexcept {return Scope(enabled?&effectiveDraw:nullptr);}
    Scope spectrumDrawing() noexcept {return Scope(enabled?&spectrumDraw:nullptr);}
    void spectralPath(bool hit) noexcept {if(enabled)++(hit?spectralHits:spectralMisses);}
    void effectivePath(bool hit) noexcept {if(enabled)++(hit?effectiveHits:effectiveMisses);}
    void grid(bool hit) noexcept {if(enabled)++(hit?gridHits:gridMisses);}
    void path(bool hit) noexcept {if(enabled)++(hit?pathHits:pathMisses);}
    RenderStats stats() const noexcept {
        RenderStats s;s.paint=paint.summary();s.refresh=refresh.summary();s.interval=interval.summary();
        if(s.interval.meanMs>0.)s.paintCallsPerSecond=1000./s.interval.meanMs;
        s.gridHits=gridHits;s.gridMisses=gridMisses;s.pathHits=pathHits;s.pathMisses=pathMisses;
        s.bandDraw=bandDraw.summary();s.spectralDraw=spectralDraw.summary();s.effectiveDraw=effectiveDraw.summary();s.spectrumDraw=spectrumDraw.summary();
        s.spectralHits=spectralHits;s.spectralMisses=spectralMisses;s.effectiveHits=effectiveHits;s.effectiveMisses=effectiveMisses;
        s.curveHits=curveHits;s.curveMisses=curveMisses;
        s.nodeGeometryHits=nodeGeometryHits;s.nodeGeometryMisses=nodeGeometryMisses;s.textHits=textHits;s.textMisses=textMisses;
        s.nodeShapeDraw=nodeShapeDraw.summary();s.nodeTextDraw=nodeTextDraw.summary();
        for(unsigned i=0;i<paintPhaseCount;++i)s.phases[i]=phaseWindows[i].summary();
        return s;
    }
private:
    bool enabled=false,hasPrevious=false;Clock::time_point previous{};
    TimingWindow paint,refresh,interval,bandDraw,spectralDraw,effectiveDraw,spectrumDraw,nodeShapeDraw,nodeTextDraw;
    std::array<TimingWindow,paintPhaseCount> phaseWindows{};
    std::uint64_t curveHits=0,curveMisses=0;
    std::uint64_t nodeGeometryHits=0,nodeGeometryMisses=0,textHits=0,textMisses=0;
    std::uint64_t gridHits=0,gridMisses=0,pathHits=0,pathMisses=0;
    std::uint64_t spectralHits=0,spectralMisses=0,effectiveHits=0,effectiveMisses=0;
};
}
