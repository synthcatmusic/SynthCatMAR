#pragma once
#include "../../PluginProcessor.h"
#include "../../DSP/EQ/AutomaticEQHostControls.h"
#include "../../DSP/EQ/EQHostParameters.h"
#include "EQGraphModel.h"
#include "FineQGroupDrag.h"
#include "FineQViewport.h"
#include "FineQLayout.h"
#include "FineQCurveGeometry.h"
#include "FineQSpectralTrace.h"
#include "FineQSpectralRibbon.h"
#include "FineQLiveDisplay.h"
#include "FineQSpectralRange.h"
#include "FineQEffectiveResponse.h"
#include "EQSpectrumModel.h"
#include "FineQAnalyzerView.h"
#include "FineQGrabDrag.h"
#include "FineQSketchSession.h"
#include "FineQMatchPanel.h"
#include "FineQInstancePanel.h"
#include "FineQPreparedGeometry.h"
#include "FineQRenderProfiler.h"
#include "FineQLivePaintMonitor.h"
#include "FineQTextLayoutCache.h"
#include <chrono>
#include <vector>
#include "EQInspector.h"
#include "../../Presets/EQPresetState.h"
#include "../../Presets/EQFactoryPresets.h"
#include "../../Presets/EQPresetFavourites.h"
#include <optional>
#include "GUI/Theme/Colours.h"

namespace synthcat::gui {
// Experimental automatic factory only. Single telemetry reader, message thread.
class EQPanel final : public juce::Component, private juce::Timer {
    using Param=juce::RangedAudioParameter;
    using APVTS=juce::AudioProcessorValueTreeState;
    using Controls=eq::AutomaticHostControls;
    // The background consumes clicks within the island; the controls remain
    // siblings above it, preserving their IDs and existing parameter bindings.
    class IslandSurface final : public juce::Component {
    public:
        std::function<void(int,int)> move;
        std::function<void()> unpin;
        void present(juce::String next,juce::Colour c,bool gain,bool extra,bool spectral,bool order){if(next==heading&&c==accent&&gain==hasGain&&extra==hasRange&&spectral==isSpectral&&order==hasOrder)return;heading=std::move(next);accent=c;hasGain=gain;hasRange=extra;isSpectral=spectral;hasOrder=order;repaint();}
        IslandSurface(){setComponentID("eq_band_island");setTitle("Floating band controls, drag header to move");setInterceptsMouseClicks(true,false);}
        void paint(juce::Graphics& g) override {
            const auto r=getLocalBounds().toFloat().reduced(1.f).withTrimmedBottom(3.f);
            g.setColour(juce::Colours::black.withAlpha(.35f));g.fillRoundedRectangle(r.translated(0.f,3.f),9.f);
            g.setGradientFill(juce::ColourGradient(theme::panel.brighter(.07f).withAlpha(.97f),r.getTopLeft(),
                                                 theme::background.withAlpha(.94f),r.getBottomLeft(),false));
            g.fillRoundedRectangle(r,9.f);
            g.setColour(accent.withAlpha(.75f));g.drawRoundedRectangle(r,9.f,1.f);
            const auto l=fineq::islandControlsLayout({0,0,getWidth(),getHeight()},hasGain,hasRange,hasOrder);
            const auto rect=[](fineq::LayoutRect v){return juce::Rectangle<int>(v.x,v.y,v.w,v.h);};
            g.setColour(theme::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
            g.drawFittedText(heading,rect(l.header),juce::Justification::centredLeft,1);
            g.drawText("Frequency",rect(l.frequencyLabel),juce::Justification::centred);
            if(hasGain)g.drawText("Gain",rect(l.gainLabel),juce::Justification::centred);
            g.drawText("Q",rect(l.qLabel),juce::Justification::centred);
            if(hasOrder)g.drawText("Order",rect(l.orderLabel),juce::Justification::centred);
            if(hasRange)g.drawText(isSpectral?"Depth":"Range",rect(l.rangeLabel),juce::Justification::centred);
        }
        void mouseDown(const juce::MouseEvent& e) override {
            dragging=e.mods.isLeftButtonDown()&&e.position.y<20.f;
            if(dragging){startMouse=e.getScreenPosition();startBounds=getPosition();}
        }
        void mouseDrag(const juce::MouseEvent& e) override {
            if(dragging&&move){const auto p=startBounds+e.getScreenPosition()-startMouse;move(p.x,p.y);}
        }
        void mouseUp(const juce::MouseEvent&) override {dragging=false;}
        void mouseDoubleClick(const juce::MouseEvent& e) override {if(e.position.y<20.f&&unpin){dragging=false;unpin();}}
        void mouseWheelMove(const juce::MouseEvent&,const juce::MouseWheelDetails&) override {}
    private:
        bool dragging=false,hasGain=true,hasRange=false,isSpectral=false,hasOrder=false;juce::Point<int> startMouse,startBounds;
        juce::String heading{"Band controls"};juce::Colour accent=theme::panelEdge;
    };
public:
    explicit EQPanel(SynthCatProcessor& p,juce::Image brandLogo):processor(p),fineqLogo(std::move(brandLogo)),matchPanel(p),instancePanel(p),inspector(p.apvts,[this]{refreshNow();}) {
        setComponentID("eq_panel");setTitle("Equalizer");
        auto& state=p.apvts;
        phaseRaw=state.getRawParameterValue(eq::hostPhaseId);budgetRaw=state.getRawParameterValue(eq::hostBudgetId);
        for(unsigned b=0;b<eq::slotCount;++b){
            nodeNumbers[b]=juce::String(b+1);
            band.addItem("Band "+nodeNumbers[b],static_cast<int>(b+1));
            for(unsigned f=0;f<eq::fieldCount;++f){auto id=eq::bandParameterId(b,f);raw[b][f]=state.getRawParameterValue(id);params[b][f]=state.getParameter(id);}
            for(unsigned f=0;f<eq::spFieldCount;++f)spRaw[b][f]=state.getRawParameterValue(eq::spectralParameterId(b,f));
            nodeRaw[b]=state.getRawParameterValue(eq::spectralNodeModeId(b));
        }
        for(unsigned f=0;f<eq::fixedFieldCount;++f)fixedRaw[f]=state.getRawParameterValue(eq::fixedFields[f].id);
        const juce::StringArray shapes{"Bell","Low Shelf","High Shelf","Low Cut","High Cut","Notch","Band Pass","Tilt Shelf","Flat Tilt","All Pass"};
        for(int i=0;i<shapes.size();++i)shape.addItem(shapes[i],i+1);
        phase.addItemList({"Minimum","Analog (exp.)","Linear"},1);
        budget.addItemList({"Minimum on prepare","4096 samples","Preset-ready (12000)","20992 samples"},1);
        band.setComponentID("eq_band_select");band.setTitle("Select EQ band");shape.setComponentID("eq_shape");shape.setTitle("Filter shape");shape.setTooltip("Incompatible notch, band-pass or all-pass order is reset to order 2 when selecting the shape.");
        phase.setComponentID("eq_phase_select");phase.setTitle("Requested phase mode");budget.setTitle("Latency reserve (requires prepare)");budget.setTooltip("Preset-ready reserves 12000 samples at prepare for live factory preset changes. Minimum lowers latency but can reject spectral or linear presets. Changing reserve requires host reinitialisation.");budget.setComponentID("eq_budget");
        enabled.setComponentID("eq_band_enabled");enabled.setTitle("Enable selected band");bypass.setComponentID("eq_local_bypass");bypass.setTitle("Equalizer bypass");
        bandMode.addItemList({"Static","Dynamic","Spectral"},1);bandMode.setComponentID("eq_band_mode");bandMode.setTitle("Band processing mode");bandMode.setTooltip("Spectral: Bell or Shelf, stereo placement, attenuation only. Incompatible settings are preserved and rejected.");
        bandMode.onChange=[this]{if(bandMode.getSelectedId()>0)setBandMode(selected,static_cast<fineq::Mode>(bandMode.getSelectedId()-1));};
        addChildComponent(island);island.move=[this](int x,int y){moveFloatingControls(x,y);};island.unpin=[this]{resetFloatingPosition();};
        for(auto* c:std::array<juce::Component*,11>{&band,&shape,&bandMode,&phase,&budget,&enabled,&bypass,&frequency,&gain,&quality,&status})addAndMakeVisible(c);
        addChildComponent(inspector);
        advanced.setComponentID("eq_advanced_toggle");advanced.setTitle("Advanced EQ inspector");
        advanced.setTooltip("Show or hide advanced band, legacy spectral region and engine controls");
        advanced.setClickingTogglesState(true);advanced.setColour(juce::TextButton::buttonOnColourId,theme::cyan.darker(.7f));
        advanced.onClick=[this]{setAdvancedInspectorVisible(advanced.getToggleState());};
        addAndMakeVisible(advanced);
        solo.setComponentID("eq_band_solo");solo.setTitle("Hold to audition selected band");
        solo.setTooltip("Hold to hear the selected band's frequency region after the master chain. Release before exporting.");
        solo.onStateChange=[this]{if(solo.isDown()){if(graphSelection[selected])processor.startBandSolo(selected);}else processor.stopBandSolo();};
        addAndMakeVisible(solo);
        floatControls.setComponentID("eq_float_controls");floatControls.setTitle("Floating band controls");floatControls.setTooltip("Float the selected band controls. Drag the island header; narrow views dock automatically.");
        floatControls.setClickingTogglesState(true);floatControls.setToggleState(floatingRequested,juce::dontSendNotification);floatControls.setColour(juce::TextButton::buttonOnColourId,theme::cyan.darker(.7f));floatControls.onClick=[this]{setFloatingControls(floatControls.getToggleState());};addAndMakeVisible(floatControls);
        presetSearch.setComponentID("eq_preset_search");presetSearch.setTextToShowWhenEmpty("Search presets",theme::textDim);presetSearch.setTitle("Search factory EQ presets");
        presetChoice.setComponentID("eq_factory_presets");presetChoice.setTextWhenNothingSelected("Factory presets");presetChoice.setTitle("Factory EQ presets");
        presetSearch.onTextChange=[this]{rebuildPresetList();};favourites.reload();rebuildPresetList();
        presetChoice.onChange=[this]{const int id=presetChoice.getSelectedId();if(id>0)loadFactory(id);};
        savePreset.setComponentID("eq_preset_save");openPreset.setComponentID("eq_preset_open");
        savePreset.onClick=[this]{choosePresetFile(true);};openPreset.onClick=[this]{choosePresetFile(false);};
        for(auto* c:std::array<juce::Component*,4>{&presetSearch,&presetChoice,&savePreset,&openPreset})addAndMakeVisible(c);
        branding.setComponentID("eq_fineq_branding");branding.setTitle("powered by FineQ");branding.setText("powered by",juce::dontSendNotification);branding.setFont(juce::Font(juce::FontOptions(10.f)));branding.setColour(juce::Label::textColourId,theme::textDim);branding.setJustificationType(juce::Justification::centredRight);addAndMakeVisible(branding);
        previousPreset.setComponentID("eq_preset_previous");nextPreset.setComponentID("eq_preset_next");favourite.setComponentID("eq_preset_favourite");onlyFavourites.setComponentID("eq_preset_favourites_only");compareA.setComponentID("eq_compare_a");compareB.setComponentID("eq_compare_b");copyCompare.setComponentID("eq_compare_copy");
        previousPreset.setTooltip("Previous preset in current search");nextPreset.setTooltip("Next preset in current search");favourite.setTooltip("Toggle favourite for current factory preset");onlyFavourites.setTooltip("Show favourites only");compareA.setTooltip("Recall A (editor session)");compareB.setTooltip("Recall B (editor session)");copyCompare.setTooltip("Copy current EQ into the other comparison slot");
        previousPreset.onClick=[this]{navigatePreset(-1);};nextPreset.onClick=[this]{navigatePreset(1);};
        favourite.onClick=[this]{if(currentFactoryId<=0)return;auto result=favourites.toggle(currentFactoryId,int(factoryBank().size()));if(result.failed())showPresetMessage(result.getErrorMessage());rebuildPresetList();refreshNow();};
        onlyFavourites.setClickingTogglesState(true);onlyFavourites.onClick=[this]{auto result=favourites.reload();if(result.failed())showPresetMessage(result.getErrorMessage());rebuildPresetList();refreshNow();};
        compareA.onClick=[this]{switchCompare(0);};compareB.onClick=[this]{switchCompare(1);};copyCompare.onClick=[this]{copyComparison();};
        for(auto* c:std::array<juce::Component*,7>{&previousPreset,&nextPreset,&favourite,&onlyFavourites,&compareA,&compareB,&copyCompare})addAndMakeVisible(c);
        for(auto* c:{&favourite,&onlyFavourites,&compareA,&compareB}){c->setColour(juce::TextButton::buttonOnColourId,theme::cyan.darker(.7f));c->setColour(juce::TextButton::textColourOnId,theme::text);}
        spectrumChoice.addItem("Off",1);
        spectrumChoice.addSectionHeading("Detail (no extra smoothing)");
        spectrumChoice.addItemList({"Input","Output","Input + Output"},2);
        spectrumChoice.addSectionHeading("Soft (visual smoothing)");
        spectrumChoice.addItemList({"In - Soft","Out - Soft","Both - Soft"},5);
        spectrumChoice.addSectionHeading("Broad (visual smoothing)");
        spectrumChoice.addItemList({"In - Broad","Out - Broad","Both - Broad"},8);
        spectrumChoice.setSelectedId(7,juce::dontSendNotification);spectrumChoice.setComponentID("eq_spectrum_view");spectrumChoice.setTitle("Programme spectrum (wet, dBFS)");
        spectrumChoice.setTooltip("Input / output spectrum, with optional visual frequency smoothing. Measurements and audio are unchanged.");
        spectrumChoice.onChange=[this]{cancelSpectrumGrab();refreshNow();};addAndMakeVisible(spectrumChoice);
        grab.setComponentID("eq_spectrum_grab");grab.setTitle("Freeze spectrum and pick a peak");
        grab.setTooltip("Freeze the measured spectrum. Click a peak for a neutral Bell or drag vertically to preview its gain, then release to apply. Output is used when both traces are shown. Escape cancels.");
        grab.setColour(juce::TextButton::buttonOnColourId,theme::cyan.darker(.7f));
        grab.onClick=[this]{if(grabFrame)cancelSpectrumGrab();else beginSpectrumGrab();};addAndMakeVisible(grab);
        sketch.setComponentID("eq_sketch");sketch.setTitle("Draw additive EQ correction");
        sketch.setTooltip("Sketch a correction in Minimum phase. Draw, release to fit, then click Apply. Escape cancels. Existing bands are preserved.");
        sketch.setColour(juce::TextButton::buttonOnColourId,theme::cyan.darker(.7f));
        sketch.onClick=[this]{
            if(sketchStage==SketchStage::ready)applySketch();
            else if(sketchStage!=SketchStage::idle)cancelSketch();
            else beginSketch();
        };
        addAndMakeVisible(sketch);
        matchButton.setComponentID("eq_match_toggle");matchButton.setTitle("Open EQ Match and Auto Gain");
        matchButton.setTooltip("Capture programme and reference, preview additive correction, measure RMS gain");
        matchButton.setClickingTogglesState(true);matchButton.setColour(juce::TextButton::buttonOnColourId,theme::cyan.darker(.7f));
        matchButton.onClick=[this]{setMatchVisible(matchButton.getToggleState());};
        matchPanel.onClose=[this]{setMatchVisible(false);};
        matchPanel.onApplied=[this](const fineq::Selection& slots){
            for(unsigned i=0;i<eq::slotCount;++i)if(slots.test(i)){select(i);break;}
            refreshNow();
        };
        addAndMakeVisible(matchButton);addChildComponent(matchPanel);matchPanel.setVisible(false);
        instanceButton.setComponentID("eq_instance_toggle");
        instanceButton.setTitle("Open Instance Manager");
        instanceButton.setClickingTogglesState(true);
        instanceButton.setColour(juce::TextButton::buttonOnColourId,theme::cyan.darker(.7f));
        instanceButton.setTooltip("Compare opted-in instances in the same manual group. Sharing persists until Off or processor destruction.");
        instanceButton.onClick=[this]{setInstanceVisible(instanceButton.getToggleState());};
        instancePanel.onClose=[this]{setInstanceVisible(false);};
        instancePanel.onChanged=[this]{updateInstanceButton();repaint();};
        addAndMakeVisible(instanceButton);addChildComponent(instancePanel);instancePanel.setVisible(false);
        perfButton.setComponentID("eq_performance_monitor");perfButton.setTitle("FineQ paint diagnostics");
        perfButton.setTooltip("Start or stop a graph-paint capture; copy the report. Not display FPS.");
        perfButton.onClick=[this]{showPerformanceMenu();};addAndMakeVisible(perfButton);
        verticalRange.addItemList({juce::String::fromUTF8("\xc2\xb1")+"3 dB",juce::String::fromUTF8("\xc2\xb1")+"6 dB",juce::String::fromUTF8("\xc2\xb1")+"12 dB",juce::String::fromUTF8("\xc2\xb1")+"30 dB"},1);
        verticalRange.setComponentID("eq_vertical_range");verticalRange.setTitle("Graph gain scale");verticalRange.setTooltip("Visual gain range only; stored gains and host latency are unchanged.");
        verticalRange.setSelectedId(4,juce::dontSendNotification);verticalRange.onChange=[this]{const int i=verticalRange.getSelectedId();if(i>=1&&i<=4)setVerticalRange(verticalChoices[unsigned(i-1)]);};addAndMakeVisible(verticalRange);
        cuts.setToggleState(true,juce::dontSendNotification);cuts.setTitle("Active spectral attenuation (dB)");cuts.setComponentID("eq_spectral_overlay");cuts.onClick=[this]{refreshNow();};addAndMakeVisible(cuts);
        phaseAttach=std::make_unique<APVTS::ComboBoxAttachment>(state,eq::hostPhaseId,phase);
        budgetAttach=std::make_unique<APVTS::ComboBoxAttachment>(state,eq::hostBudgetId,budget);
        bypassAttach=std::make_unique<APVTS::ButtonAttachment>(state,eq::hostBypassId,bypass);
        band.setSelectedId(1,juce::dontSendNotification);
        band.onChange=[this]{select(static_cast<unsigned>(std::max(1,band.getSelectedId())-1));};
        shape.onChange=[this]{if(shape.getSelectedId()>0){const unsigned v=static_cast<unsigned>(shape.getSelectedId()-1);const auto& b=controls.fixed.base.bands[selected];
            if(controls.fixed.nodeModes[selected]!=0.f&&v>2){refreshNow();return;}
            if((v==5||v==6)&&std::fmod(b[eq::order],2.f)!=0.f)writeComplete(eq::order,2.f);
            if(v==9&&std::floor(b[eq::order])!=b[eq::order])writeComplete(eq::order,2.f);
            writeComplete(eq::shape,static_cast<float>(v));refreshNow();}};
        enabled.onClick=[this]{
            if(controls.fixed.nodeModes[selected]!=0.f){
                endGestures();eq::EQPresetState before;
                if(!eq::captureEQPreset(processor.apvts,before)){showPresetMessage("Cannot capture EQ state");return;}
                auto next=before;next.controls.base.bands[selected][eq::enabled]=enabled.getToggleState()?1.f:0.f;
                const auto applied=processor.applyEQPreset(next,&before);
                if(applied.failed()){showPresetMessage(applied.getErrorMessage());return;}
            }else writeComplete(eq::enabled,enabled.getToggleState()?1.f:0.f);
            refreshNow();
        };
        setupSlider(frequency,eq::hz,"Frequency"," Hz",10,30000,0,1000);
        setupSlider(gain,eq::gain,"Gain"," dB",-30,30,.1,0);
        setupSlider(quality,eq::q,"Q","",.1,30,0,.70710678);
        addChildComponent(orderControl);setupSlider(orderControl,eq::order,"Order","",1,16,.5,2);
        addChildComponent(rangeControl);setupSlider(rangeControl,eq::range,"Range"," dB",-30,30,.1,-6);
        rangeControl.setComponentID("eq_float_range");
        status.setComponentID("eq_status");status.setFont(juce::Font(juce::FontOptions(11.f)));status.setJustificationType(juce::Justification::centredLeft);
        setWantsKeyboardFocus(true);refreshNow();
    }
    ~EQPanel() override {matchPanel.shutdown();processor.stopBandSolo();stopTimer();processor.setEQProgrammeEnabled(false);processor.selectEQSpectralDetail(eq::slotCount);endGestures();}
    void visibilityChanged() override {if(isVisible()){refreshNow();telemetryNextTick=false;startTimerHz(60);}else{setMatchVisible(false);setInstanceVisible(false);stopTimer();renderProfiler.breakCadence();livePaint.suspend();processor.setEQProgrammeEnabled(false);processor.selectEQSpectralDetail(eq::slotCount);spectrumValid=false;cancelSpectrumGrab();endGestures();hasLive=false;}}
    void parentHierarchyChanged() override {visibilityChanged();}
    void setMatchVisible(bool show){
        matchButton.setToggleState(show,juce::dontSendNotification);
        if(show){livePaint.suspend();setInstanceVisible(false);endGestures();cancelSketch();cancelSpectrumGrab();processor.stopBandSolo();}
        matchPanel.setOpen(show);
        if(show)matchPanel.toFront(false);
        repaint();
    }
    void setInstanceVisible(bool show){
        instanceButton.setToggleState(show,juce::dontSendNotification);
        if(show){livePaint.suspend();setMatchVisible(false);endGestures();cancelSketch();cancelSpectrumGrab();processor.stopBandSolo();}
        const bool changed=instancePanel.isVisible()!=show;
        instancePanel.setOpen(show);
        sketch.setEnabled(!show);
        if(show){grab.setEnabled(false);solo.setEnabled(false);}
        if(changed&&isVisible())refreshFloating();
        if(show)instancePanel.toFront(false);
        updateInstanceButton();repaint();
    }
    void updateInstanceButton(){
        const auto group=processor.requestedInstanceGroup();
        const auto name=group?"Peers G"+juce::String(int(group)):juce::String("Instances");
        if(instanceButton.getButtonText()!=name)instanceButton.setButtonText(name);
        const auto accent=group?theme::cyan:theme::text;
        if(instanceButton.findColour(juce::TextButton::textColourOffId)!=accent)instanceButton.setColour(juce::TextButton::textColourOffId,accent);
    }
    bool hasCurrentCurve() const noexcept {return curve.valid&&validRequest&&curve.revision==revision;}
    bool hasLiveDisplay() const noexcept {
        return fineq::liveDisplayCurrent(snapshot,rate,channels,hasLive&&processor.eqStreamActive(),bypass.getToggleState(),
            std::chrono::steady_clock::now()-lastDisplay<std::chrono::milliseconds(750),processor.eqControlStatus(),
            processor.eqRequestedBankRevision(),processor.eqAppliedRevision());
    }
    bool hasLiveSpectralDisplay() const noexcept {return hasLiveDisplay()&&fineq::spectralDisplayAvailable(snapshot);}
    bool hasEffectiveResponse() const noexcept {
        return effectiveAllowed&&effectiveCurve.valid&&hasCurrentCurve()&&hasLiveDisplay()&&
            effectiveCurve.generation==effectiveGeneration&&effectiveCurve.bankRevision==snapshot.bankRevision&&
            snapshot.sampleClock>=effectiveCurve.sampleClock&&snapshot.sampleClock-effectiveCurve.sampleClock<=static_cast<std::uint64_t>(rate*.25);
    }
    const fineq::SpectralRangePreview* selectedSpectralRange() const noexcept {
        const auto& r=spectralRange.get();
        return hasCurrentCurve()&&graphSelection[selected]&&controls.fixed.nodeModes[selected]!=0.f&&
            controls.fixed.base.bands[selected][eq::enabled]!=0.f&&r.valid&&r.slot==selected&&r.rate==rate?&r:nullptr;
    }
    bool hasSelectedSpectralDetail() const noexcept {
        return cuts.getToggleState()&&graphSelection[selected]&&controls.fixed.nodeModes[selected]!=0.f&&
            controls.fixed.base.bands[selected][eq::enabled]!=0.f&&hasCurrentCurve()&&hasLiveSpectralDisplay()&&
            snapshot.spectralDetailSlot==selected&&snapshot.spectralNodeActive[selected]&&
            snapshot.spectral.bins<=snapshot.spectralDetail.size();
    }
    const std::array<float,EQGraphResult::points>* dynamicRangeCurve(unsigned i) const noexcept {
        return i<eq::slotCount&&hasCurrentCurve()&&curve.dynamic[i]?&curve.dynamicEndpoint[i]:nullptr;
    }
    bool hasProgrammeSpectrum() const noexcept {return spectrumValid;}
    void enableRenderProfiling(bool enabled) noexcept {renderProfiler.enable(enabled);}
    // Development capture only; never saved or exposed as an audio parameter.
    void startPerformanceCapture(){livePaint.start();lastPerfUpdate=0.;updatePerformanceButton();}
    void stopPerformanceCapture(){livePaint.stop();updatePerformanceButton();}
    fineq::LivePaintMonitor::Report performanceCaptureStats() const noexcept {return livePaint.report(perfNow());}
    juce::String performanceCaptureReport() const {
        const auto r=performanceCaptureStats();
        const auto count=[](std::uint64_t v){return juce::String(static_cast<juce::uint64>(v));};
        const auto timing=[&](const char* name,const fineq::TimingSummary& s){
            return juce::String(name)+" (last "+count(s.count)+") mean/P95/P99/max ms: "+
                juce::String(s.meanMs,3)+" / "+juce::String(s.p95Ms,3)+" / "+juce::String(s.p99Ms,3)+" / "+juce::String(s.maxMs,3)+"\n";
        };
        juce::String out="FineQ live graph paint diagnostic\n";
        out+="Panel at report: "+juce::String(getWidth())+"x"+juce::String(getHeight())+" logical px\n";
        out+="State: "+juce::String(r.active?(r.recent?"capturing":"waiting/paused"):"stopped")+"\n";
        out+="Paint calls: "+count(r.totalPaints)+"; intervals: "+count(r.totalIntervals)+"\n";
        out+="Rolling paint calls/s: "+(r.interval.count?juce::String(r.cadence,2):juce::String("unavailable"))+"\n";
        out+=timing("Paint",r.paint)+timing("Start-to-start interval",r.interval);
        out+="Session paints >16.67 ms: "+count(r.slowPaints)+" / "+count(r.totalPaints)+"\n";
        out+="Session intervals >16.67 ms: "+count(r.slowIntervals)+" / "+count(r.totalIntervals)+"\n";
        out+="Session max paint/interval ms: "+juce::String(r.maxPaintMs,3)+" / "+juce::String(r.maxIntervalMs,3)+"\n";
        out+="Scope: EQPanel::paint with graph clip intersection while showing; partial paints possible. Not presented FPS, GPU time or child paint. Hidden/overlay gaps excluded.\n";
        return out;
    }
    // Diagnostic A/B only: message thread, no host parameter or saved state.
    void useCachedTextForBenchmark(bool enabled) noexcept {benchmarkCachedText=enabled;}
    fineq::RenderStats renderStatistics() const noexcept {return renderProfiler.stats();}
    void refreshNow(bool pollTelemetry=true){
        const auto timing=renderProfiler.refreshing();
        if(isVisible()){instancePanel.poll();updateInstanceButton();}
        processor.setEQProgrammeEnabled(isVisible()&&spectrumChoice.getSelectedId()!=1);
        const auto now=std::chrono::steady_clock::now();const auto epoch=processor.eqProgrammeEpoch(),token=processor.eqProgrammeToken();
        if(!processor.eqStreamActive()||spectrum.epoch!=epoch||spectrum.captureToken!=token||spectrumChoice.getSelectedId()==1||now-lastSpectrum>std::chrono::milliseconds(750))spectrumValid=false;
        if(pollTelemetry&&spectrumChoice.getSelectedId()!=1&&processor.readEQProgramme(programmeFrame))spectrumWorker.request(programmeFrame);
        EQSpectrumResult result;if(spectrumWorker.read(result)&&processor.eqStreamActive()&&result.epoch==epoch&&result.captureToken==token&&spectrumChoice.getSelectedId()!=1){spectrum=result;spectrumValid=true;lastSpectrum=now;}

        // A failed prepare may leave the stream active but no EQ bank. Never
        // continue displaying the preceding bank in that case.
        if(!processor.eqStreamActive()||processor.eqAcceptedRevision()==0)hasLive=false;
        else if(pollTelemetry&&processor.readEQDisplay(snapshot)){hasLive=true;lastDisplay=now;}
        // A prepared host can be paused before the first telemetry frame.
        // Never derive its editing frequency axis from an old or absent frame.
        const auto geometry=fineq::preparedGeometry(processor.eqStreamActive(),processor.getSampleRate(),processor.getMainBusNumInputChannels());
        if(hasLive&&!geometry.matches(snapshot.sampleRate,snapshot.channels))hasLive=false;
        if(spectrumValid&&!geometry.matches(spectrum.rate,spectrum.channels))spectrumValid=false;
        if(spectrumValid)analyzerDisplay.update(spectrum,fineq::analyzerView(spectrumChoice.getSelectedId()).smoothing);
        else analyzerDisplay.clear();
        analyzerMotion.update(analyzerDisplay,std::chrono::duration<double>(now.time_since_epoch()).count());
        const double nextRate=geometry.rate;const unsigned nextChannels=geometry.channels;
        const auto previous=controls;readControls();graphSelection&=visibleBands();
        solo.setEnabled(!instancePanel.isVisible()&&graphSelection[selected]&&controls.fixed.base.bands[selected][eq::enabled]!=0.f&&!bypass.getToggleState()&&processor.eqStreamActive()&&processor.getMonitorMode()==SynthCatProcessor::MonitorMode::Stereo&&!processor.monitorIsActive());
        processor.selectEQSpectralDetail(isVisible()&&cuts.getToggleState()&&graphSelection[selected]&&controls.fixed.nodeModes[selected]!=0.f&&controls.fixed.base.bands[selected][eq::enabled]!=0.f?selected:eq::slotCount);
        const bool changed=!requested||!(previous==controls)||nextRate!=rate||nextChannels!=channels;
        if(changed){
            const bool geometryChanged=nextRate!=rate||nextChannels!=channels;
            const bool responseChanged=!requested||geometryChanged||!sameRequestedGraph(previous.fixed,controls.fixed);
            if(geometryChanged)curve.valid=false;
            rate=nextRate;channels=nextChannels;requested=true;
            eq::FixedEQConfiguration c;
            if(eq::decodeUnifiedHostControls(controls.fixed,rate,channels,c)){
                if(responseChanged||!validRequest){++revision;worker.request({c,rate,channels,revision});}
                validRequest=true;
            }else {if(validRequest||responseChanged)++revision;validRequest=false;curve.valid=false;}
        }
        if(grabFrame&&!grabFrameCurrent())cancelSpectrumGrab();
        pollSketch();
        grab.setEnabled(!instancePanel.isVisible()&&sketchStage==SketchStage::idle&&(grabFrame.has_value()||(spectrumValid&&spectrum.rate==rate&&spectrum.channels==channels)));
        EQGraphResult next;if(worker.read(next)&&validRequest&&next.rate==rate&&next.channels==channels&&next.revision<=revision&&next.revision>=curve.revision){if(next.valid||next.revision==revision){curve=std::move(next);invalidateBandGeometry();}}
        // Intermediate visual ticks still accept worker results and host edits.
        // Explicit refreshes retain the complete control synchronisation contract.
        if(pollTelemetry||changed){syncControls();refreshFloating();if(inspector.isVisible())inspector.sync(controls.fixed,selected,channels,graphSelection[selected]);refreshPresetIndicators();}
        // Frozen response with requested geometry and last applied total gain.
        // Never present it as a measured output curve or a crossfaded bank.
        liveDynamicValid=false;
        if(graphSelection[selected]&&dynamicRangeCurve(selected)&&hasLiveDisplay()&&snapshot.dynamic[selected].active){
            const double applied=snapshot.dynamic[selected].appliedDb;
            if(liveDynamicSlot!=selected||liveDynamicRevision!=revision||liveDynamicDb!=applied){
                if(dynamicResponse(curve.dynamicSettings[selected],rate,applied,liveDynamicCurve)){
                    liveDynamicSlot=selected;liveDynamicRevision=revision;liveDynamicDb=applied;liveDynamicValid=true;
                }
            }else liveDynamicValid=true;
        }
        spectralRange.update(controls,rate,channels,graphSelection[selected]&&controls.fixed.nodeModes[selected]!=0.f&&controls.fixed.base.bands[selected][eq::enabled]!=0.f?selected:eq::slotCount);
        updateEffective(changed);
        const auto control=processor.eqControlStatus();
        const juce::StringArray names{"Stopped","Accepted","Rejected","Unavailable","Needs prepare","Busy"};
        auto label=control>=0&&control<names.size()?names[control]:juce::String("Unavailable");
        if(hasLive){label+="  |  Active "+juce::String(snapshot.mode==eq::HostEQMode::minimum?"Minimum":snapshot.mode==eq::HostEQMode::linear?"Linear":"Analog")+"  /  "+juce::String(snapshot.latency)+" smp";
            if(snapshot.targetRevision!=0||processor.eqRequestedBankRevision()!=processor.eqAppliedRevision())label+="  |  Pending bank";}
        else label+="  |  Preview "+juce::String(rate/1000.,1)+" kHz / "+juce::String(channels==1?"mono":"stereo");
        if(!validRequest||(curve.revision==revision&&!curve.valid))label+="  |  Invalid curve";else if(curve.revision!=revision)label+="  |  Updating curve";
        if(bypass.getToggleState())label+="  |  EQ bypassed";
        if(processor.bandSoloRequested()||processor.bandSoloActive())label="BAND SOLO - AUDITION ONLY | "+label;
        if(sketchStage!=SketchStage::idle){
            const auto hint=sketchStage==SketchStage::armed?juce::String("Sketch: draw additive correction"):
                sketchStage==SketchStage::drawing?juce::String("Sketch: release to calculate"):
                sketchStage==SketchStage::fitting?juce::String("Sketch: fitting filters"):
                "Sketch: "+juce::String(int(sketchFit.count))+" bands | RMS "+juce::String(sketchFit.rms,2)+" dB | Max "+juce::String(sketchFit.maximum,2)+" dB | Apply";
            label=hint+" | "+label;
        }else if(presetMessage.isNotEmpty()&&now-presetMessageTime<std::chrono::seconds(8))label=presetMessage+" | "+label;
        else if(currentFactoryId>0)label+="  |  "+factoryDescription(currentFactoryId);
        status.setColour(juce::Label::textColourId,control==2||control==4?theme::warning:theme::textDim);status.setText(label,juce::dontSendNotification);status.setTooltip(label);
        repaint();
    }
    // Editor-session layout only. No parameter writes, bank or latency changes.
    void setAdvancedInspectorVisible(bool show){
        advanced.setToggleState(show,juce::dontSendNotification);
        if(inspector.isVisible()==show)return;
        endGestures();inspector.setVisible(show);resized();refreshNow();
    }
    juce::Rectangle<float> graphBounds() const noexcept {return graph;}
    double verticalRangeDb() const noexcept {return verticalDb;}
    bool setVerticalRange(double db){
        if(!fineq::VerticalRange::valid(db))return false;
        if(db==verticalDb)return true;
        endGestures();verticalDb=db;
        for(unsigned i=0;i<verticalChoices.size();++i)if(verticalChoices[i]==db)verticalRange.setSelectedId(int(i+1),juce::dontSendNotification);
        refreshFloating();repaint();return true;
    }
    bool floatingControlsActive() const noexcept {return floatingActive;}
    bool floatingPositionPinned() const noexcept {return islandPosition.has_value();}
    void resetFloatingPosition(){islandPosition.reset();refreshFloating();repaint();}
    void clearGraphSelection(){endGestures();graphSelection.reset();selectionAnchor=fineq::noSlot;processor.selectEQSpectralDetail(eq::slotCount);if(inspector.isVisible())inspector.sync(controls.fixed,selected,channels,false);refreshFloating();repaint();}
    void setFloatingControls(bool show){
        floatControls.setToggleState(show,juce::dontSendNotification);
        if(floatingRequested==show)return;
        floatingRequested=show;resized();repaint();
    }
    bool moveFloatingControls(int x,int y){
        if(!floatingActive||!island.isVisible())return false;
        const auto bounds=graph.getSmallestIntegerContainer();
        const auto p=fineq::placeBandIsland({bounds.getX(),bounds.getY(),bounds.getWidth(),bounds.getHeight()},x,y);
        if(p.empty())return false;
        islandPosition=juce::Point<int>{p.x,p.y};
        positionIsland(p);refreshFloating();return true;
    }
    void resized() override {
        endGestures();
        const auto l=fineq::bandControlLayout(getWidth(),getHeight(),inspector.isVisible(),floatingRequested);
        const auto rect=[](fineq::LayoutRect v){return juce::Rectangle<int>(v.x,v.y,v.w,v.h);};
        auto top=rect(l.header);bypass.setBounds(top.removeFromRight(76));budget.setBounds(top.removeFromRight(std::min(156,top.getWidth()/2)).reduced(2,0));phase.setBounds(top.removeFromRight(std::min(130,top.getWidth()/2)).reduced(2,0));floatControls.setBounds(top.removeFromRight(std::min(60,std::max(0,top.getWidth()-110))).reduced(1,1));
        auto presetRow=rect(l.presets);sketch.setBounds(presetRow.removeFromRight(std::min(66,presetRow.getWidth()/5)).reduced(1,1));grab.setBounds(presetRow.removeFromRight(52).reduced(1,1));solo.setBounds(presetRow.removeFromRight(52).reduced(1,1));openPreset.setBounds(presetRow.removeFromRight(54).reduced(1,1));savePreset.setBounds(presetRow.removeFromRight(54).reduced(1,1));favourite.setBounds(presetRow.removeFromRight(32).reduced(1,1));nextPreset.setBounds(presetRow.removeFromRight(25).reduced(1,1));previousPreset.setBounds(presetRow.removeFromRight(25).reduced(1,1));presetSearch.setBounds(presetRow.removeFromLeft(std::min(130,presetRow.getWidth()/3)).reduced(1,1));presetChoice.setBounds(presetRow.reduced(1,1));
        advanced.setBounds(rect(l.advanced).reduced(1,1));auto spectrumRow=rect(l.tools);verticalRange.setBounds(spectrumRow.removeFromRight(std::min(86,spectrumRow.getWidth()/4)).reduced(1,1));spectrumChoice.setBounds(spectrumRow.removeFromLeft(std::min(122,spectrumRow.getWidth()/2)).reduced(1,1));cuts.setBounds(spectrumRow.removeFromLeft(std::min(128,std::max(0,spectrumRow.getWidth()-144))).reduced(1,1));onlyFavourites.setBounds(spectrumRow.removeFromLeft(48).reduced(1,1));compareA.setBounds(spectrumRow.removeFromLeft(24).reduced(1,1));compareB.setBounds(spectrumRow.removeFromLeft(24).reduced(1,1));copyCompare.setBounds(spectrumRow.removeFromLeft(48).reduced(1,1));
        auto footer=rect(l.footer);auto mark=footer.removeFromRight(142);matchButton.setBounds(footer.removeFromRight(std::min(86,footer.getWidth()/3)).reduced(2,5));instanceButton.setBounds(footer.removeFromRight(std::min(94,footer.getWidth()/3)).reduced(2,5));logoBounds=mark.removeFromRight(78).reduced(2,1);branding.setBounds(mark);
        const int perfWidth=std::min(66,std::max(0,footer.getWidth()-64));
        perfButton.setBounds(footer.removeFromRight(perfWidth>=42?perfWidth:0).reduced(2,5));status.setBounds(footer.reduced(0,4));
        inspector.setBounds(rect(l.inspector));graph=rect(l.graph).toFloat();
        const auto initial=fineq::defaultBandIsland(l.graph);
        const bool nextFloating=floatingRequested&&l.bandSelect.empty()&&!initial.empty();
        dockSelectBounds=rect(l.bandSelect);dockValuesBounds=rect(l.bandValues);
        if(nextFloating!=floatingActive){
            floatingActive=nextFloating;
            for(auto* s:{&frequency,&gain,&quality,&orderControl,&rangeControl}){
                s->setSliderStyle(floatingActive?juce::Slider::RotaryHorizontalVerticalDrag:juce::Slider::LinearHorizontal);
                s->setTextBoxStyle(floatingActive?juce::Slider::TextBoxBelow:juce::Slider::TextBoxRight,false,72,floatingActive?18:22);
            }
        }
        refreshFloating();
        const int matchTop=l.tools.bottom();
        matchPanel.setBounds(10,matchTop,std::max(0,getWidth()-20),std::max(0,l.footer.y-matchTop));
        instancePanel.setBounds(matchPanel.getBounds());
        if(matchPanel.isVisible())matchPanel.toFront(false);
        if(instancePanel.isVisible())instancePanel.toFront(false);
        floatControls.setTooltip(floatingRequested&&!floatingActive?"Floating controls docked: not enough plot space":"Float the selected band controls; drag the header to move");
        repaint();
    }
    void paint(juce::Graphics& g) override {
        const auto timing=renderProfiler.painting();
        LivePaintScope liveScope(livePaint,livePaint.running()&&isShowing()&&!graph.isEmpty()&&
            !matchPanel.isVisible()&&!instancePanel.isVisible()&&g.clipRegionIntersects(graph.getSmallestIntegerContainer()));
        auto phases=renderProfiler.paintPhases();
        g.fillAll(theme::panel);g.setColour(theme::text);g.setFont(juce::Font(juce::FontOptions(15.f).withStyle("Bold")));g.drawText("EQUALIZER",10,10,110,24,juce::Justification::centredLeft);
        if(fineqLogo.isValid())g.drawImageWithin(fineqLogo,logoBounds.getX(),logoBounds.getY(),logoBounds.getWidth(),logoBounds.getHeight(),juce::RectanglePlacement::centred);
        if(graph.isEmpty()||instancePanel.isVisible())return;
        const bool sharedOverlay=!grabFrame&&sketchStage==SketchStage::idle&&instancePanel.overlayActive();
        g.setColour(theme::background);g.fillRoundedRectangle(graph,4.f);g.setFont(juce::Font(juce::FontOptions(10.f)));
        const EQGraphScale scale(rate);
        prepareRenderCache();
        for(const auto& tick:gridTicks){g.setColour(tick.axis?theme::textDim:theme::panelEdge);if(tick.vertical)g.drawVerticalLine(tick.position,graph.getY(),graph.getBottom());else g.drawHorizontalLine(tick.position,graph.getX(),graph.getRight());
            if(tick.label.isNotEmpty()){g.setColour(theme::textDim);g.drawText(tick.label,tick.labelBounds,tick.vertical?juce::Justification::centred:juce::Justification::centredRight);}}
        {juce::Graphics::ScopedSaveState clipped(g);g.reduceClipRegion(graph.getSmallestIntegerContainer());
         phases.next(fineq::PaintPhase::programme);
         if(grabFrame){
             const auto& data=grabOutput?grabFrame->output:grabFrame->input;
             drawSpectrum(g,data,grabOutput?theme::cyan:theme::textDim,.17f,.85f);
          }else if(sharedOverlay){
            // Physical frequency mapping, not the EQ gain axis. Use an
            // unclamped log coordinate and clip at the actual viewport edges.
            const auto x=[&](double hz){return graph.getX()+graph.getWidth()*float(viewport.toView(std::log(hz/10.)/std::log(scale.topHz/10.)));};
            instancePanel.drawShared(g,graph,x);
          }else if(spectrumValid&&analyzerMotion.valid&&spectrum.rate==rate&&spectrum.channels==channels){
            const auto view=fineq::analyzerView(spectrumChoice.getSelectedId());
            if(view.input)drawSpectrum(g,analyzerMotion.result.input,theme::textDim,.17f,.65f);
            if(view.output)drawSpectrum(g,analyzerMotion.result.output,theme::cyan,.13f,.8f);
         }
         if(cuts.getToggleState()&&!hasSelectedSpectralDetail()&&hasLiveSpectralDisplay()){std::array<float,EQGraphResult::points> cut{};for(unsigned i=0;i<cut.size();++i){const double f=scale.frequency(double(i)/(cut.size()-1));const auto k=std::min(snapshot.spectral.bins-1,static_cast<unsigned>(std::lround(f*2.*(snapshot.spectral.bins-1)/rate)));float a=0.f;for(unsigned c=0;c<snapshot.spectral.channels;++c)a=std::max(a,snapshot.spectral.attenuation[c][k]);cut[i]=-a;}drawCurve(g,CurveRole::combinedCut,cut,juce::Colours::orange.withAlpha(.8f),1.2f);}
         phases.next(fineq::PaintPhase::curves);
         if(curve.valid&&validRequest&&curve.rate==rate&&curve.channels==channels){const auto alpha=curve.revision==revision?1.f:.35f;
            // Each fill is the actual requested stationary band response.
            // Draw unselected bands first, selected bands above them.
            for(unsigned pass=0;pass<2;++pass)for(unsigned i=0;i<eq::slotCount;++i)
                if(curve.enabled[i]&&controls.fixed.base.bands[i][eq::enabled]!=0.f&&graphSelection[i]==(pass==1))
                    drawBandArea(g,i,colour(i),alpha,pass==1);
            // The configured endpoint is a potential range, not measured reduction.
            // Suppress stale envelopes while a new graph request is pending.
            for(unsigned pass=0;pass<2;++pass)for(unsigned i=0;i<eq::slotCount;++i)
                if(const auto* endpoint=dynamicRangeCurve(i);endpoint&&graphSelection[i]==(pass==1))
                    drawDynamicArea(g,i,colour(i),pass==1);
            if(liveDynamicValid&&hasLiveDisplay()&&graphSelection[selected]&&hasCurrentCurve())
                drawCurve(g,CurveRole::liveDynamic,liveDynamicCurve,colour(selected).brighter(.25f),2.f);
            if(const auto* range=selectedSpectralRange();range&&range->hasCut)
                drawSpectralBandTrace(g,range->cuts,range->bins,true);
            if(hasSelectedSpectralDetail())drawSpectralBandTrace(g,snapshot.spectralDetail,snapshot.spectral.bins,false);
            const bool effective=hasEffectiveResponse();
            drawCurve(g,CurveRole::baseLeft,curve.left,theme::text.withAlpha(alpha*(effective?.45f:1.f)),effective?1.f:2.f);
            if(channels==2&&curve.right!=curve.left)drawCurve(g,CurveRole::baseRight,curve.right,theme::cyan.withAlpha(alpha*(effective?.40f:1.f)),1.5f);
            if(effective)drawEffective(g);
         }
         phases.next(fineq::PaintPhase::nodes);
         drawNodes(g,scale);
         if(grabFrame){
             const auto& peaks=grabOutput?grabFrame->outputPeaks:grabFrame->inputPeaks;
             for(std::size_t i=0;i<peaks.count;++i){
                 const auto& peak=peaks.points[i];if(!viewport.contains(EQGraphScale(rate).x(peak.hz)))continue;
                 const auto pt=grabMarker(peak);
                 g.setColour(juce::Colours::orange);g.fillEllipse(pt.x-4.f,pt.y-4.f,8.f,8.f);
                 g.setColour(theme::text);g.drawEllipse(pt.x-5.f,pt.y-5.f,10.f,10.f,1.f);
             }
             if(grabDrag&&grabDrag->index<peaks.count){
                 const auto& peak=peaks.points[grabDrag->index];const auto from=grabMarker(peak);
                 const auto y=graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::nodeY(grabDrag->gainDb,verticalDb));
                 g.setColour(theme::cyan);g.drawLine(from.x,from.y,from.x,y,1.f);
                 g.drawEllipse(from.x-7.f,y-7.f,14.f,14.f,2.f);
                 g.drawText(juce::String(grabDrag->gainDb,1)+" dB",juce::Rectangle<float>(from.x+9.f,y-9.f,65.f,18.f),juce::Justification::centredLeft);
             }
          }
          if(sketchStage==SketchStage::drawing||sketchStage==SketchStage::fitting||sketchStage==SketchStage::ready){
              drawSketchCurve(g,sketchStroke.curve(),juce::Colours::orange);
              if(sketchStage==SketchStage::ready)drawSketchCurve(g,sketchFit.response,theme::cyan);
          }
          if(rectangleActive){auto rect=juce::Rectangle<float>::leftTopRightBottom(std::min(clickPosition.x,rectangleEnd.x),std::min(clickPosition.y,rectangleEnd.y),std::max(clickPosition.x,rectangleEnd.x),std::max(clickPosition.y,rectangleEnd.y));g.setColour(theme::cyan.withAlpha(.12f));g.fillRect(rect);g.setColour(theme::cyan.withAlpha(.8f));g.drawRect(rect,1.f);}
        }
        phases.next(fineq::PaintPhase::labels);
        if(sharedOverlay||spectrumChoice.getSelectedId()!=1){g.setColour(theme::textDim);for(int db=-100;db<=0;db+=20){const auto y=graph.getY()+graph.getHeight()*static_cast<float>(-db/100.);drawCachedText(axisText[static_cast<unsigned>((db+100)/20)],g,juce::String(db),juce::Rectangle<int>(static_cast<int>(graph.getRight())+2,static_cast<int>(y)-7,28,14).toFloat(),juce::Justification::centredLeft);}}
        g.setColour(theme::textDim);auto legend=juce::String(hasEffectiveResponse()?"Base dim | Effective estimate L gold / R lavender | row power":hasCurrentCurve()?"Requested base response | L / R power":"Base response updating | L / R power");if(graphSelection[selected]&&dynamicRangeCurve(selected)){legend+=" | Dynamic range";if(liveDynamicValid&&hasLiveDisplay())legend+=" | Applied "+juce::String(liveDynamicDb,1)+" dB (preview)";}
        if(controls.fixed.nodeModes[selected]!=0.f){legend+=" | Spectral";if(hasLiveSpectralDisplay()&&snapshot.spectralNodeActive[selected]&&controls.fixed.base.bands[selected][eq::enabled]!=0.f)legend+=" -"+juce::String(snapshot.spectralNodePeak[selected],1)+" dB";else if(controls.fixed.base.bands[selected][eq::enabled]!=0.f)legend+=" (requested)";else legend+=" (disabled)";}
        if(const auto* range=selectedSpectralRange())
            legend+=range->hasCut?" | Depth limit -"+juce::String(range->depth,1)+" dB (target)":" | Spectral target neutral";
        if(hasSelectedSpectralDetail())legend+=" | Selected spectral cuts (max ch)";
        if(viewport.span()<1.)legend+=" | Zoom "+juce::String(1./viewport.span(),1)+"x";
        drawCachedText(legendText[0],g,legend,graph.getSmallestIntegerContainer().withHeight(16).reduced(4,0).toFloat(),juce::Justification::centredLeft,true);
        if(sharedOverlay){
            g.setColour(theme::textDim);drawCachedText(legendText[1],g,"Shared full-chain POST (dBFS): local cyan / remote violet | potential overlap orange",graph.getSmallestIntegerContainer().withTrimmedTop(16).withHeight(14).reduced(4,0).toFloat(),juce::Justification::centredLeft,true);
        }else if(spectrumChoice.getSelectedId()!=1){g.setColour(theme::textDim);drawCachedText(legendText[1],g,grabFrame?(grabOutput?"Frozen output | Click a marked peak":"Frozen input | Click a marked peak"):spectrumValid?(hasSelectedSpectralDetail()?"Pre grey / Wet post cyan (dBFS) | Selected cut in band colour":"Pre grey / Wet post cyan (dBFS) | Combined cuts orange"):"Waiting for programme spectrum (dBFS)",graph.getSmallestIntegerContainer().withTrimmedTop(16).withHeight(14).reduced(4,0).toFloat(),juce::Justification::centredLeft,true);}
        if(!floatingActive){g.setColour(theme::textDim);const auto label=[&](unsigned slot,const juce::Slider& s,const char* name){if(s.isVisible()&&!s.getBounds().isEmpty())drawCachedText(dockText[slot],g,name,juce::Rectangle<int>(s.getX(),s.getY()-12,s.getWidth(),12).toFloat(),juce::Justification::centred);};label(0,frequency,"Frequency");label(1,gain,"Gain");label(2,quality,"Q");label(3,orderControl,"Order");label(4,rangeControl,controls.fixed.nodeModes[selected]!=0.f?"Depth":"Range");}
    }
    // View-only controls; do not write APVTS or request a new DSP topology.
    const fineq::Viewport& frequencyViewport() const noexcept{return viewport;}
    bool zoomFrequencyView(double anchor,double factor){endGestures();const bool ok=viewport.zoom(anchor,factor);if(ok){refreshFloating();repaint();}return ok;}
    bool panFrequencyView(double dx){endGestures();const bool ok=viewport.pan(dx);if(ok){refreshFloating();repaint();}return ok;}
    void resetFrequencyView(){endGestures();viewport.reset();refreshFloating();repaint();}
    double frequencyAtView(double x) const noexcept{return EQGraphScale(rate).frequency(viewport.toFull(x));}
    // Shared message-thread entry point for graph clicks and native integration tests.
    // No implicit bypass, phase, reservation or independent spectral-region changes.
    bool createBandAt(double x,double y,fineq::Mode mode,bool forceBell=false,const eq::EQPresetState* expected=nullptr){
        endGestures();
        eq::EQPresetState before;
        if(!eq::captureEQPreset(processor.apvts,before)){showPresetMessage("Cannot capture EQ state");return false;}
        if(expected&&!samePreset(before,*expected)){showPresetMessage("EQ changed during Grab; cancelled");return false;}
        eq::HostControls defaults;
        for(unsigned i=0;i<eq::slotCount;++i)for(unsigned f=0;f<eq::fieldCount;++f){
            const auto v=before.controls.base.bands[i][f];
            auto* p=params[i][f];if(!p){showPresetMessage("EQ parameter unavailable");return false;}
            defaults.bands[i][f]=isDefaultField(i,f,v)?v:p->convertFrom0to1(p->getDefaultValue());
        }
        const double sr=processor.getSampleRate()>0?processor.getSampleRate():48000.;
        const unsigned width=unsigned(processor.getMainBusNumInputChannels());
        const auto full=(std::isfinite(x)&&x>=0.&&x<=1.)?viewport.toFull(x):x;
        fineq::Edit edit;const auto result=forceBell?
            fineq::proposeGrabBell(before.controls,full,fineq::VerticalRange::gain(y,verticalDb),sr,width,edit,defaults):
            fineq::proposeCreate(before.controls,{},mode,full,y,sr,width,edit,defaults,verticalDb);
        if(result!=fineq::Result::ok){
            showPresetMessage(result==fineq::Result::full?"No free EQ bands or spectral lanes":result==fineq::Result::unsupported?"Spectral mode requires Bell/Shelf, stereo and nonpositive range":"Band incompatible with current EQ mode");
            return false;
        }
        const auto applied=processor.applyEQPreset({edit.after,before.bypass,before.autoGainDb},&before);
        if(applied.failed()){showPresetMessage(applied.getErrorMessage());return false;}
        select(edit.slot);showPresetMessage(before.bypass!=0?"Band created | EQ bypassed":"Band created");return true;
    }
    bool setBandMode(unsigned i,fineq::Mode mode){
        endGestures();eq::EQPresetState before;
        if(!eq::captureEQPreset(processor.apvts,before)||i>=eq::slotCount||!bandOccupied(before.controls,i)){showPresetMessage("Select a configured band");return false;}
        fineq::Edit edit;const double sr=processor.getSampleRate()>0?processor.getSampleRate():48000.;
        const auto result=fineq::proposeMode(before.controls,i,mode,sr,unsigned(processor.getMainBusNumInputChannels()),edit);
        if(result!=fineq::Result::ok){showPresetMessage(result==fineq::Result::full?"No free spectral lanes":"Mode incompatible with band settings or phase");return false;}
        const auto applied=processor.applyEQPreset({edit.after,before.bypass,before.autoGainDb},&before);
        if(applied.failed()){showPresetMessage(applied.getErrorMessage());return false;}
        showPresetMessage("Band mode requested");return true;
    }
    juce::RangedAudioParameter* parameterForControl(const juce::Component& c) const {
        if(auto* p=inspector.parameterForControl(c))return p;
        if(&c==&frequency)return params[selected][eq::hz];
        if(&c==&gain)return params[selected][eq::gain];
        if(&c==&quality)return params[selected][eq::q];
        if(&c==&rangeControl)return params[selected][eq::range];
        if(&c==&orderControl)return params[selected][eq::order];
        if(&c==&shape)return params[selected][eq::shape];
        if(&c==&enabled)return params[selected][eq::enabled];
        if(&c==&phase)return processor.apvts.getParameter(eq::hostPhaseId);
        if(&c==&bypass)return processor.apvts.getParameter(eq::hostBypassId);
        // Band mode changes multiple host parameters, so has no unique ID.
        return nullptr;
    }
    fineq::Selection selectedGraphBands() const noexcept {return graphSelection;}
    void selectGraphNode(unsigned hit,fineq::Action action){
        endGestures();readControls();const auto visible=visibleBands();
        graphSelection=fineq::selectNodes(controls.fixed,graphSelection,selectionAnchor,hit,action,visible);
        if(hit<eq::slotCount&&visible[hit]&&graphSelection[hit]){
            selected=hit;if(action!=fineq::Action::rangeSelection)selectionAnchor=hit;
        }else{for(unsigned i=0;i<eq::slotCount;++i)if(graphSelection[i]){selected=i;break;}}
        band.setSelectedId(int(selected+1),juce::dontSendNotification);refreshNow();
    }
    bool adjustGraphWheel(unsigned hit,double amount,fineq::Modifiers modifiers){
        endGestures();eq::EQPresetState before;
        if(!eq::captureEQPreset(processor.apvts,before)||hit>=eq::slotCount||!bandOccupied(before.controls,hit))return false;
        fineq::Selection targets=graphSelection&visibleBands(before.controls);
        if(!targets[hit]){targets.reset();targets.set(hit);}
        const auto action=fineq::resolve(fineq::Context::node,fineq::Event::wheel,modifiers,targets.any());
        eq::FixedHostControls next;
        const double sr=processor.getSampleRate()>0?processor.getSampleRate():48000.;
        const auto result=fineq::proposeWheel(before.controls,targets,amount,modifiers.shift,action,sr,unsigned(processor.getMainBusNumInputChannels()),next);
        if(result!=fineq::Result::ok){showPresetMessage("Wheel adjustment incompatible with selected bands");return false;}
        const auto applied=processor.applyEQPreset({next,before.bypass,before.autoGainDb},&before);
        if(applied.failed()){showPresetMessage(applied.getErrorMessage());return false;}
        graphSelection=targets;selected=hit;selectionAnchor=hit;band.setSelectedId(int(hit+1),juce::dontSendNotification);refreshNow();return true;
    }
    void mouseWheelMove(const juce::MouseEvent& e,const juce::MouseWheelDetails& wheel) override{
        if(sketchStage!=SketchStage::idle)return;
        if(grabFrame&&graph.contains(e.position))return;
        if(wheel.deltaY==0.f)return;
        if(frequencyRuler().contains(e.position)){zoomFrequencyView(double(e.position.x-graph.getX())/graph.getWidth(),std::exp2(std::clamp(double(wheel.deltaY),-1.,1.)*2.));return;}
        if(!graph.contains(e.position))return;
        readControls();const auto pick=fineq::hitTest(visibleNodes(),e.position.x,e.position.y,13.,graphSelection.any()?selected:fineq::noSlot);
        if(pick!=fineq::noSlot)adjustGraphWheel(pick,double(wheel.deltaY)*10.,{e.mods.isCtrlDown(),e.mods.isAltDown(),e.mods.isShiftDown()});
    }
    bool beginGroupDrag(unsigned hit,fineq::Modifiers modifiers){
        endGestures();
        eq::EQPresetState before;if(!eq::captureEQPreset(processor.apvts,before)||hit>=eq::slotCount||!bandOccupied(before.controls,hit)||(modifiers.ctrl&&modifiers.alt))return false;
        graphSelection&=visibleBands(before.controls);
        if(!graphSelection[hit]){graphSelection.reset();graphSelection.set(hit);}
        selected=hit;selectionAnchor=hit;band.setSelectedId(int(hit+1),juce::dontSendNotification);
        groupDrag.emplace(GroupDrag{});auto& d=*groupDrag;d.base=before;d.expected=before;d.targets=graphSelection;d.modifiers=modifiers;
        d.rate=processor.getSampleRate()>0?processor.getSampleRate():48000.;d.channels=unsigned(processor.getMainBusNumInputChannels());
        d.axis=modifiers.ctrl?fineq::DragAxis::quality:fineq::DragAxis::both;d.axisLocked=!modifiers.alt;d.viewSpan=viewport.span();d.verticalDb=verticalDb;
        refreshNow();return true;
    }
    bool updateGroupDrag(double dx,double dy,bool force=false){
        if(!groupDrag)return false;
        auto& d=*groupDrag;const auto now=std::chrono::steady_clock::now();
        if(!force&&now-d.lastWrite<std::chrono::milliseconds(33))return true;
        if(!d.axisLocked){if(dx==0.&&dy==0.)return true;d.axis=std::abs(dx)*graph.getWidth()>=std::abs(dy)*graph.getHeight()?fineq::DragAxis::frequency:fineq::DragAxis::gain;d.axisLocked=true;}
        const double sr=processor.getSampleRate()>0?processor.getSampleRate():48000.;
        if(sr!=d.rate||unsigned(processor.getMainBusNumInputChannels())!=d.channels){endGestures();return false;}
        eq::FixedHostControls next;const auto result=fineq::proposeGroupDrag(d.base.controls,d.targets,dx*d.viewSpan,dy,d.axis,d.modifiers.shift,d.rate,d.channels,next,d.verticalDb);
        if(result!=fineq::Result::ok){endGestures();showPresetMessage("Group drag incompatible with selected bands");return false;}
        const auto applied=processor.applyEQPreset({next,d.base.bypass,d.base.autoGainDb},&d.expected,&d.hostGestures);
        if(applied.failed()){processor.parameterHistory.invalidate();endGestures();showPresetMessage(applied.getErrorMessage());return false;}
        if(!eq::captureEQPreset(processor.apvts,d.expected)){processor.parameterHistory.invalidate();endGestures();return false;}
        d.lastWrite=now;refreshNow(false);return true;
    }
    void finishGroupDrag(){endGestures();refreshFloating();repaint();}
    bool undoEdit(){endGestures();const bool ok=processor.replayParameterEdit(false);refreshNow();return ok;}
    bool redoEdit(){endGestures();const bool ok=processor.replayParameterEdit(true);refreshNow();return ok;}
    bool beginSpectrumGrab(){
        cancelSketch();refreshNow();
        if(!spectrumValid||spectrum.rate!=rate||spectrum.channels!=channels||!isVisible())return false;
        const auto view=fineq::analyzerView(spectrumChoice.getSelectedId());
        const auto& peaks=view.output?spectrum.outputPeaks:spectrum.inputPeaks;
        if(!peaks.count){showPresetMessage("No prominent spectrum peaks");return false;}
        const auto frozen=spectrum;
        clearGraphSelection();grabFrame=frozen;grabOutput=view.output;
        grab.setToggleState(true,juce::dontSendNotification);
        if(isShowing())grabKeyboardFocus();
        repaint();return true;
    }
    void cancelSpectrumGrab(){
        grabClick=false;grabDrag.reset();
        if(!grabFrame)return;
        grabFrame.reset();grab.setToggleState(false,juce::dontSendNotification);repaint();
    }
    const fineq::SpectrumPeaks* spectrumGrabPeaks() const noexcept {
        return grabFrame?&(grabOutput?grabFrame->outputPeaks:grabFrame->inputPeaks):nullptr;
    }
    bool grabSpectrumPeak(std::size_t i,double gainDb=0.,const eq::EQPresetState* expected=nullptr){
        if(!grabFrameCurrent()){cancelSpectrumGrab();return false;}
        const auto* peaks=spectrumGrabPeaks();
        if(!peaks||i>=peaks->count||!std::isfinite(gainDb)||std::abs(gainDb)>verticalDb)return false;
        const auto hz=peaks->points[i].hz;
        const auto full=EQGraphScale(rate).x(hz);
        if(!viewport.contains(full))return false;
        // The spectrum uses a dBFS axis, not the EQ gain axis. Never turn
        // measured peak level into gain; use the relative drag or neutral click.
        if(!createBandAt(viewport.toView(full),fineq::VerticalRange::y(gainDb,verticalDb),fineq::Mode::stationary,true,expected))return false;
        cancelSpectrumGrab();return true;
    }
    bool beginSpectrumPeakDrag(std::size_t i){
        if(!grabFrameCurrent()||graph.isEmpty())return false;
        const auto* peaks=spectrumGrabPeaks();
        if(!peaks||i>=peaks->count||!viewport.contains(EQGraphScale(rate).x(peaks->points[i].hz)))return false;
        GrabDrag next;next.index=i;next.graph=graph;next.range=verticalDb;next.start=viewport.start();next.span=viewport.span();
        if(!eq::captureEQPreset(processor.apvts,next.expected))return false;
        grabDrag=next;repaint();return true;
    }
    bool updateSpectrumPeakDrag(double dy){
        if(!grabDrag)return false;
        const auto& d=*grabDrag;
        if(!grabFrameCurrent()||d.graph!=graph||d.range!=verticalDb||d.start!=viewport.start()||d.span!=viewport.span()){
            cancelSpectrumGrab();return false;
        }
        double gainDb=0.;
        if(!fineq::spectrumDragGain(dy,d.graph.getHeight(),d.range,gainDb))return false;
        grabDrag->gainDb=gainDb;repaint();return true;
    }
    bool finishSpectrumPeakDrag(double dy){
        if(!updateSpectrumPeakDrag(dy))return false;
        const auto d=*grabDrag;grabDrag.reset();
        const bool ok=grabSpectrumPeak(d.index,d.gainDb,&d.expected);
        if(!ok)cancelSpectrumGrab();
        return ok;
    }
    bool beginSketch(){
        endGestures();cancelSpectrumGrab();refreshNow();
        if(!isVisible()||graph.isEmpty()||!processor.eqStreamActive()||controls.fixed.base.phase!=0.f){
            showPresetMessage("Sketch requires active Minimum phase EQ");return false;
        }
        clearGraphSelection();sketchStage=SketchStage::armed;updateSketchButton();
        if(isShowing())grabKeyboardFocus();
        repaint();return true;
    }
    void cancelSketch(){
        if(sketchStage==SketchStage::idle)return;
        sketchStage=SketchStage::idle;sketchStroke.clear();sketchFit={};
        if(sketchWorker)sketchWorker->cancel();
        updateSketchButton();repaint();
    }
    bool beginSketchStroke(double x,double y){
        if(sketchStage!=SketchStage::armed)return false;
        eq::EQPresetState before;
        if(!eq::captureEQPreset(processor.apvts,before)||before.controls.base.phase!=0.f)return false;
        const double sr=processor.getSampleRate();const auto ch=unsigned(processor.getMainBusNumInputChannels());
        if(!processor.eqStreamActive()||sr!=rate||ch!=channels||!std::isfinite(sr)||sr<8000.||sr>384000.||(ch!=1&&ch!=2))return false;
        for(unsigned i=0;i<eq::slotCount;++i)for(unsigned j=0;j<eq::fieldCount;++j){
            auto* p=params[i][j];if(!p)return false;
            const auto v=before.controls.base.bands[i][j];
            sketchDefaults.bands[i][j]=isDefaultField(i,j,v)?v:p->convertFrom0to1(p->getDefaultValue());
        }
        sketchLimit=fineq::sketchBudget(before.controls,sketchDefaults);
        if(!sketchLimit){showPresetMessage("No free EQ bands for Sketch");return false;}
        if(!sketchStroke.begin(viewport,verticalDb,x,y))return false;
        sketchBefore=before;sketchRate=sr;sketchChannels=ch;sketchStage=SketchStage::drawing;
        updateSketchButton();repaint();return true;
    }
    bool updateSketchStroke(double x,double y){
        if(sketchStage!=SketchStage::drawing)return false;
        const bool ok=sketchStroke.append(x,y);if(ok)repaint();return ok;
    }
    bool finishSketchStroke(){
        if(sketchStage!=SketchStage::drawing)return false;
        if(!sketchStroke.finish()){cancelSketch();return false;}
        if(!sketchContextCurrent()){cancelSketch();return false;}
        try{
            if(!sketchWorker)sketchWorker=std::make_unique<fineq::SketchWorker>();
            sketchTicket=sketchWorker->submit(sketchStroke.curve(),sketchRate,sketchLimit);
        }catch(...){cancelSketch();showPresetMessage("Cannot start Sketch worker");return false;}
        sketchStage=SketchStage::fitting;updateSketchButton();repaint();return true;
    }
    const fineq::SketchFit* sketchPreview()const noexcept{return sketchStage==SketchStage::ready?&sketchFit:nullptr;}
    bool applySketch(){
        if(sketchStage!=SketchStage::ready)return false;
        eq::EQPresetState current;
        if(!sketchContextCurrent()||!eq::captureEQPreset(processor.apvts,current)||!samePreset(current,sketchBefore)){
            cancelSketch();showPresetMessage("EQ changed; Sketch cancelled");return false;
        }
        fineq::SketchEdit edit;
        const auto result=fineq::proposeSketch(current.controls,sketchFit,sketchRate,sketchChannels,edit,sketchDefaults);
        if(result!=fineq::Result::ok||edit.added.none()){
            cancelSketch();showPresetMessage("Sketch cannot add bands");return false;
        }
        const auto applied=processor.applyEQPreset({edit.after,current.bypass,current.autoGainDb},&current);
        cancelSketch();
        if(applied.failed()){showPresetMessage(applied.getErrorMessage());return false;}
        graphSelection=edit.added;
        for(unsigned i=0;i<eq::slotCount;++i)if(graphSelection[i]){selected=i;break;}
        selectionAnchor=selected;band.setSelectedId(int(selected+1),juce::dontSendNotification);
        showPresetMessage("Sketch bands created");refreshNow();return true;
    }
    bool keyPressed(const juce::KeyPress& key) override {
        if(instancePanel.isVisible()&&key.getKeyCode()==juce::KeyPress::escapeKey){setInstanceVisible(false);return true;}
        if(matchPanel.isVisible()&&key.getKeyCode()==juce::KeyPress::escapeKey){setMatchVisible(false);return true;}
        if(sketchStage!=SketchStage::idle&&key.getKeyCode()==juce::KeyPress::escapeKey){cancelSketch();return true;}
        if(grabFrame&&key.getKeyCode()==juce::KeyPress::escapeKey){cancelSpectrumGrab();return true;}
        return false; // allow MAR's global shortcuts to propagate
    }
    void mouseDown(const juce::MouseEvent& e) override {
        if(sketchStage!=SketchStage::idle){
            if(sketchStage==SketchStage::armed&&e.mods.isLeftButtonDown()&&graph.contains(e.position)){
                grabKeyboardFocus();beginSketchStroke(double(e.position.x-graph.getX())/graph.getWidth(),double(e.position.y-graph.getY())/graph.getHeight());
            }
            return;
        }
        endGestures();
        if(!e.mods.isLeftButtonDown())return;
        if(frequencyRuler().contains(e.position)){
            if(e.getNumberOfClicks()>1){resetFrequencyView();return;}
            rulerActive=true;rulerStart=e.position;rulerBase=viewport;return;
        }
        if(!graph.contains(e.position))return;
        if(isShowing())grabKeyboardFocus();
        if(grabFrame){
            grabClick=true;grabStart=e.position;
            const auto* peaks=spectrumGrabPeaks();std::size_t best=peaks->count;float distance=14.f;
            for(std::size_t i=0;i<peaks->count;++i){
                if(!viewport.contains(EQGraphScale(rate).x(peaks->points[i].hz)))continue;
                const auto d=grabMarker(peaks->points[i]).getDistanceFrom(e.position);
                if(d<distance){distance=d;best=i;}
            }
            if(best<peaks->count)beginSpectrumPeakDrag(best);
            return;
        }
        // Avoid creating twice when the first click of a double click created a
        // cut/notch whose displayed node is vertically offset from the click.
        if(e.getNumberOfClicks()>1&&lastClickCreated&&e.position.getDistanceFrom(lastCreatePosition)<13.f){lastClickCreated=false;return;}
        lastClickCreated=false;
        readControls();
        const auto pick=fineq::hitTest(visibleNodes(),e.position.x,e.position.y,13.,graphSelection.any()?selected:fineq::noSlot);
        if(pick==fineq::noSlot){
            pendingClick=true;clickPosition=e.position;clickModifiers={e.mods.isCtrlDown(),e.mods.isAltDown(),e.mods.isShiftDown()};clickCount=e.getNumberOfClicks();return;
        }
        pendingNode=pick;clickPosition=e.position;clickModifiers={e.mods.isCtrlDown(),e.mods.isAltDown(),e.mods.isShiftDown()};
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if(sketchStage!=SketchStage::idle){
            if(sketchStage==SketchStage::drawing&&!graph.isEmpty())updateSketchStroke(double(e.position.x-graph.getX())/graph.getWidth(),double(e.position.y-graph.getY())/graph.getHeight());
            return;
        }
        if(grabClick){if(grabDrag&&e.mouseWasDraggedSinceMouseDown())updateSpectrumPeakDrag(double(e.position.y-grabStart.y));return;}
        if(rulerActive){updateRuler(e.position);return;}
        if(pendingClick&&e.mouseWasDraggedSinceMouseDown()){pendingClick=false;rectangleActive=true;}
        if(rectangleActive){rectangleEnd={std::clamp(e.position.x,graph.getX(),graph.getRight()),std::clamp(e.position.y,graph.getY(),graph.getBottom())};repaint();return;}
        if(graph.isEmpty())return;
        if(pendingNode!=fineq::noSlot&&e.mouseWasDraggedSinceMouseDown()){
            const auto hit=pendingNode;const auto position=clickPosition;const auto modifiers=clickModifiers;
            if(!beginGroupDrag(hit,modifiers))return;clickPosition=position;
        }
        if(groupDrag){
            bandDragCursor=e.position;
            updateIslandDragOpacity();
            updateGroupDrag(double(e.position.x-clickPosition.x)/graph.getWidth(),double(e.position.y-clickPosition.y)/graph.getHeight());
        }
    }
    void mouseUp(const juce::MouseEvent& e) override{
        if(sketchStage!=SketchStage::idle){
            if(sketchStage==SketchStage::drawing&&!graph.isEmpty()){
                updateSketchStroke(double(e.position.x-graph.getX())/graph.getWidth(),double(e.position.y-graph.getY())/graph.getHeight());finishSketchStroke();
            }
            return;
        }
        if(grabClick){
            grabClick=false;
            if(grabDrag){
                const bool dragged=e.mouseWasDraggedSinceMouseDown();
                if(dragged||graph.contains(e.position)){
                    if(finishSpectrumPeakDrag(dragged?double(e.position.y-grabStart.y):0.)){lastClickCreated=true;lastCreatePosition=e.position;}
                }else{grabDrag.reset();repaint();}
            }
            return;
        }
        if(rulerActive){updateRuler(e.position);endGestures();refreshFloating();return;}
        if(groupDrag){if(!graph.isEmpty())updateGroupDrag(double(e.position.x-clickPosition.x)/graph.getWidth(),double(e.position.y-clickPosition.y)/graph.getHeight(),true);finishGroupDrag();return;}
        if(pendingNode!=fineq::noSlot){
            const auto hit=pendingNode;const auto modifiers=clickModifiers;endGestures();
            if(e.mouseWasDraggedSinceMouseDown())return;
            const auto action=fineq::resolve(fineq::Context::node,fineq::Event::click,modifiers,graphSelection.any());
            if(action==fineq::Action::select||action==fineq::Action::toggleSelection||action==fineq::Action::rangeSelection)selectGraphNode(hit,action);
            return;
        }
        if(rectangleActive){
            readControls();const auto end=juce::Point<float>{std::clamp(e.position.x,graph.getX(),graph.getRight()),std::clamp(e.position.y,graph.getY(),graph.getBottom())};
            const auto group=fineq::rectangleSelection(visibleNodes(),clickPosition.x,clickPosition.y,end.x,end.y);
            endGestures();graphSelection=group;
            if(!group[selected])for(unsigned i=0;i<eq::slotCount;++i)if(group[i]){selected=i;break;}
            selectionAnchor=group.any()?selected:fineq::noSlot;band.setSelectedId(int(selected+1),juce::dontSendNotification);refreshNow();return;
        }
        const bool click=pendingClick&&!e.mouseWasDraggedSinceMouseDown()&&graph.contains(e.position)&&graph.contains(clickPosition);
        const auto position=clickPosition;const auto modifiers=clickModifiers;const auto count=clickCount;
        endGestures();if(!click)return;
        const auto action=fineq::resolve(fineq::Context::background,count>1?fineq::Event::doubleClick:fineq::Event::click,modifiers,graphSelection.any());
        if(action==fineq::Action::deselect){clearGraphSelection();return;}
        if(action!=fineq::Action::create&&action!=fineq::Action::createDynamic&&action!=fineq::Action::createSpectral)return;
        const auto mode=action==fineq::Action::createSpectral?fineq::Mode::spectral:action==fineq::Action::createDynamic?fineq::Mode::dynamic:fineq::Mode::stationary;
        lastClickCreated=createBandAt(double(position.x-graph.getX())/graph.getWidth(),double(position.y-graph.getY())/graph.getHeight(),mode);
        lastCreatePosition=position;
    }
private:
    enum class SketchStage {idle,armed,drawing,fitting,ready};
    bool sketchContextCurrent()const noexcept{
        return isVisible()&&processor.eqStreamActive()&&processor.getSampleRate()==sketchRate&&
            unsigned(processor.getMainBusNumInputChannels())==sketchChannels&&rate==sketchRate&&channels==sketchChannels;
    }
    void updateSketchButton(){
        sketch.setButtonText(sketchStage==SketchStage::ready?"Apply":sketchStage==SketchStage::idle?"Sketch":"Cancel");
        sketch.setToggleState(sketchStage!=SketchStage::idle,juce::dontSendNotification);
    }
    void pollSketch(){
        if(sketchStage==SketchStage::idle)return;
        if(!isVisible()||!processor.eqStreamActive()||controls.fixed.base.phase!=0.f||
           (sketchStage!=SketchStage::armed&&!sketchContextCurrent())){cancelSketch();return;}
        if(sketchStage!=SketchStage::fitting||!sketchWorker)return;
        fineq::SketchWorker::Completion completion;
        if(!sketchWorker->read(completion)||completion.ticket!=sketchTicket)return;
        if(!completion.fit.valid||completion.fit.count==0){cancelSketch();showPresetMessage("Sketch produced no filters");return;}
        sketchFit=completion.fit;sketchStage=SketchStage::ready;updateSketchButton();
    }
    void drawSketchCurve(juce::Graphics& g,const fineq::SketchFit::Curve& data,juce::Colour colour){
        juce::Path path;
        for(std::size_t i=0;i<data.size();++i){
            const auto x=graphX(double(i)/double(data.size()-1));
            const auto y=graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(data[i],verticalDb));
            if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);
        }
        g.setColour(colour);g.strokePath(path,juce::PathStrokeType(2.f));
    }
    bool grabFrameCurrent() const noexcept {
        return grabFrame&&isVisible()&&processor.eqStreamActive()&&grabFrame->epoch==processor.eqProgrammeEpoch()&&
            grabFrame->captureToken==processor.eqProgrammeToken()&&grabFrame->rate==rate&&grabFrame->channels==channels&&spectrumChoice.getSelectedId()!=1;
    }
    juce::Point<float> grabMarker(const fineq::SpectrumPeak& peak) const noexcept {
        return {graphX(EQGraphScale(rate).x(peak.hz)),graph.getY()+graph.getHeight()*static_cast<float>(fineq::analyzerY(peak.db))};
    }
    bool hasRangeControl() const noexcept {
        const auto m=fineq::mode(controls.fixed,selected);
        return m!=fineq::Mode::stationary&&controls.fixed.base.bands[selected][eq::shape]<=2.f;
    }
    bool hasOrderControl() const noexcept {return fineq::contextualInspectorRows(controls.fixed,selected,true)[eq::order];}
    void setIslandOpacity(float alpha){
        if(alpha==islandOpacity)return;
        islandOpacity=alpha;
        // The island and its controls are siblings, so fade every member,
        // including hidden optional controls that may reappear later.
        for(auto* c:std::array<juce::Component*,10>{&island,&band,&enabled,&bandMode,&shape,&frequency,&gain,&quality,&rangeControl,&orderControl})
            c->setAlpha(alpha);
    }
    void updateIslandDragOpacity(){
        const auto b=island.getBounds();
        const auto cursor=bandDragCursor.value_or(juce::Point<float>{});
        setIslandOpacity(fineq::bandIslandOpacity({b.getX(),b.getY(),b.getWidth(),b.getHeight()},
            floatingActive&&island.isVisible()&&groupDrag.has_value()&&bandDragCursor.has_value(),cursor.x,cursor.y));
    }
    void showBandControls(bool show){
        for(auto* c:std::array<juce::Component*,6>{&band,&enabled,&bandMode,&shape,&frequency,&quality})c->setVisible(show);
        gain.setVisible(show&&gainShape());
        rangeControl.setVisible(show&&hasRangeControl());
        orderControl.setVisible(show&&hasOrderControl());
    }
    void refreshFloating(){
        if(instancePanel.isVisible()){island.setVisible(false);showBandControls(false);return;}
        if(!floatingActive){setIslandOpacity(1.f);island.setVisible(false);island.setBounds({});showBandControls(true);positionBandControls(dockSelectBounds,dockValuesBounds);return;}
        const EQGraphScale scale(rate);
        const bool show=graphSelection[selected]&&bandOccupied(controls.fixed,selected)&&viewport.contains(scale.x(controls.fixed.base.bands[selected][eq::hz]));
        if(!show){
            if(island.isVisible())endGestures();
            island.setVisible(false);showBandControls(false);return;
        }
        const auto m=fineq::mode(controls.fixed,selected);const bool spectral=m==fineq::Mode::spectral;
        const auto accent=colour(selected);const bool extra=hasRangeControl();
        auto heading="Band "+juce::String(selected+1)+" | "+juce::String(spectral?"Spectral":m==fineq::Mode::dynamic?"Dynamic":"Static");
        heading+=islandPosition?" | Pinned (double-click to follow)":" | Drag to pin";
        island.present(heading,accent,gainShape(),extra,spectral,hasOrderControl());
        for(auto* slider:{&frequency,&gain,&quality,&rangeControl,&orderControl})if(slider->findColour(juce::Slider::rotarySliderFillColourId)!=accent)slider->setColour(juce::Slider::rotarySliderFillColourId,accent);
        const auto bounds=graph.getSmallestIntegerContainer();
        const fineq::LayoutRect g{bounds.getX(),bounds.getY(),bounds.getWidth(),bounds.getHeight()};
        const auto pt=node(selected);
        const bool editing=groupDrag.has_value()||rulerActive||std::any_of(gestures.begin(),gestures.end(),[](auto* p){return p!=nullptr;});
        const auto old=island.getBounds();
        const auto p=islandPosition?fineq::placeBandIsland(g,islandPosition->x,islandPosition->y):
            editing&&island.isVisible()?fineq::placeBandIsland(g,old.getX(),old.getY()):fineq::contextualBandIsland(g,juce::roundToInt(pt.x),juce::roundToInt(pt.y));
        if(p.empty()){island.setVisible(false);showBandControls(false);setIslandOpacity(1.f);return;}
        positionIsland(p);island.setVisible(true);showBandControls(true);updateIslandDragOpacity();
    }
    void positionBandControls(juce::Rectangle<int> selectRow,juce::Rectangle<int> bottom){
        band.setBounds(selectRow.removeFromLeft(std::min(106,selectRow.getWidth()/4)).reduced(1,0));
        enabled.setBounds(selectRow.removeFromLeft(std::min(86,selectRow.getWidth()/3)));
        bandMode.setBounds(selectRow.removeFromLeft(std::min(108,selectRow.getWidth()/2)).reduced(2,0));shape.setBounds(selectRow.reduced(2,0));
        const auto l=fineq::dockedBandValuesLayout({bottom.getX(),bottom.getY(),bottom.getWidth(),bottom.getHeight()},gainShape(),hasRangeControl(),hasOrderControl());
        const auto place=[](juce::Component& c,fineq::LayoutRect v){const juce::Rectangle<int> b(v.x,v.y,v.w,v.h);if(c.getBounds()!=b)c.setBounds(b);};
        place(frequency,l.frequency);place(gain,l.gain);place(quality,l.q);place(orderControl,l.order);place(rangeControl,l.range);
    }
    void positionIsland(fineq::LayoutRect p){
        island.setBounds(p.x,p.y,p.w,p.h);
        const auto l=fineq::islandControlsLayout(p,gainShape(),hasRangeControl(),hasOrderControl());
        const auto rect=[](fineq::LayoutRect v){return juce::Rectangle<int>(v.x,v.y,v.w,v.h);};
        const auto place=[&](juce::Component& c,fineq::LayoutRect v){const auto b=rect(v);if(c.getBounds()!=b)c.setBounds(b);};
        place(band,l.band);place(enabled,l.enabled);place(bandMode,l.mode);place(shape,l.shape);
        place(frequency,l.frequency);place(gain,l.gain);place(quality,l.q);place(orderControl,l.order);place(rangeControl,l.range);
    }
    static const decltype(eq::factory::makeBank())& factoryBank(){static const auto bank=eq::factory::makeBank();return bank;}
    void rebuildPresetList(){
        presetChoice.clear(juce::dontSendNotification);const auto search=presetSearch.getText().trim();
        const auto& bank=factoryBank();juce::StringArray categories;
        const auto label=[](std::string_view s){return juce::String::fromUTF8(s.data(),int(s.size()));};
        for(const auto& p:bank)categories.addIfNotAlreadyThere(label(p.category));
        // Group appended recipes without renumbering existing factory item IDs.
        for(const auto& cat:categories){bool heading=false;
            for(size_t i=0;i<bank.size();++i){const auto& p=bank[i];if(label(p.category)!=cat)continue;const auto name=label(p.name);
                if(search.isNotEmpty()&&!(cat+" "+name).containsIgnoreCase(search))continue;
                if(onlyFavourites.getToggleState()&&!favourites.contains(int(i+1)))continue;
                if(!heading){presetChoice.addSectionHeading(cat);heading=true;}presetChoice.addItem(name,int(i+1));}}
    }
    void showPresetMessage(const juce::String& text){presetMessage=text;presetMessageTime=std::chrono::steady_clock::now();refreshNow();}
    static juce::String factoryDescription(int id){
        const auto& p=factoryBank()[size_t(id-1)];const auto& c=p.controls.fixed;int bands=0,dyn=0,sp=0,legacy=0;
        for(unsigned i=0;i<eq::slotCount;++i)if(c.base.bands[i][eq::enabled]!=0){++bands;if(c.nodeModes[i]!=0.f)++sp;else if(c.base.bands[i][eq::dynamic]!=0)++dyn;}
        if(c.global[eq::spectralEnabled]!=0)for(const auto& b:c.spectral)if(b[eq::spEnabled]!=0)++legacy;
        auto text=juce::String::fromUTF8(p.category.data(),int(p.category.size()))+" | "+juce::String(bands)+" bands, "+juce::String(dyn)+" dynamic, "+juce::String(sp)+" spectral nodes"+(legacy?" + "+juce::String(legacy)+" legacy regions":juce::String{})+" | "+(c.base.phase==2?"Linear":c.base.phase==1?"Analog (exp.)":"Minimum");
        if(p.stereoOnly)text+=" | Stereo only";return text;
    }
    static bool samePreset(const eq::EQPresetState& a,const eq::EQPresetState& b){eq::AutomaticHostControls x,y;x.fixed=a.controls;y.fixed=b.controls;return a.bypass==b.bypass&&a.autoGainDb==b.autoGainDb&&x==y;}
    void refreshPresetIndicators(){
        if(currentFactoryId>0&&(!factoryReference||!samePreset(*factoryReference,{controls.fixed,processor.apvts.getRawParameterValue(eq::hostBypassId)->load(),processor.getEQAutoGainDb()})))currentFactoryId=0;
        const auto name=currentFactoryId>0?juce::String::fromUTF8(factoryBank()[size_t(currentFactoryId-1)].name.data(),int(factoryBank()[size_t(currentFactoryId-1)].name.size())):juce::String("Custom");
        if(presetChoice.getTextWhenNothingSelected()!=name)presetChoice.setTextWhenNothingSelected(name);
        presetChoice.setTooltip(currentFactoryId>0?factoryDescription(currentFactoryId):"Custom EQ settings; choose a factory preset");
        favourite.setEnabled(currentFactoryId>0);favourite.setToggleState(currentFactoryId>0&&favourites.contains(currentFactoryId),juce::dontSendNotification);
        compareA.setToggleState(activeCompare==0,juce::dontSendNotification);compareB.setToggleState(activeCompare==1,juce::dontSendNotification);
        previousPreset.setEnabled(presetChoice.getNumItems()>0);nextPreset.setEnabled(presetChoice.getNumItems()>0);
    }
    bool loadPreset(const eq::EQPresetState& state,int factoryId=0){endGestures();const auto result=processor.applyEQPreset(state);
        if(result.wasOk()){graphSelection.reset();selectionAnchor=fineq::noSlot;currentFactoryId=factoryId;if(factoryId>0){eq::EQPresetState ref;if(eq::captureEQPreset(processor.apvts,ref))factoryReference=ref;else currentFactoryId=0;}else factoryReference.reset();}
        presetChoice.setSelectedId(0,juce::dontSendNotification);showPresetMessage(result.wasOk()?juce::String("Preset requested"):result.getErrorMessage());return result.wasOk();}
    void loadFactory(int id){if(id<=0||id>int(factoryBank().size()))return;const auto& p=factoryBank()[size_t(id-1)];if(loadPreset({p.controls.fixed,0},id))navigationId=id;}
    void navigatePreset(int direction){const int n=presetChoice.getNumItems();if(n<=0)return;int index=-1;for(int i=0;i<n;++i)if(presetChoice.getItemId(i)==navigationId)index=i;
        const int next=index<0?(direction>0?0:n-1):(index+direction+n)%n;loadFactory(presetChoice.getItemId(next));}
    struct CompareSlot{eq::EQPresetState state;int factoryId=0;};
    bool captureComparison(CompareSlot& out){readControls();refreshPresetIndicators();if(!eq::captureEQPreset(processor.apvts,out.state))return false;out.factoryId=currentFactoryId;return true;}
    void switchCompare(unsigned target){if(target==activeCompare)return;CompareSlot current;if(!captureComparison(current)){showPresetMessage("Cannot capture EQ state");return;}
        if(!comparison[target])comparison[target]=current;
        const auto next=*comparison[target];if(!loadPreset(next.state,next.factoryId))return;comparison[activeCompare]=current;activeCompare=target;if(next.factoryId>0)navigationId=next.factoryId;refreshNow();}
    void copyComparison(){CompareSlot current;if(!captureComparison(current)){showPresetMessage("Cannot capture EQ state");return;}comparison[1-activeCompare]=current;showPresetMessage(activeCompare==0?"Copied A to B":"Copied B to A");}

    void choosePresetFile(bool saving){
        if(presetChooser)return;
        eq::EQPresetState state;juce::String document;
        if(saving){unsigned required=0;if(!eq::captureEQPreset(processor.apvts,state)||!eq::validateEQPreset(state,rate,channels,required)){showPresetMessage("Cannot save invalid EQ state");return;}document=eq::encodeEQPreset(state);}
        presetChooser=std::make_unique<juce::FileChooser>(saving?"Save EQ preset":"Open EQ preset",juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),"*.smteq");
        auto safe=juce::Component::SafePointer<EQPanel>(this);
        presetChooser->launchAsync(juce::FileBrowserComponent::canSelectFiles|(saving?(juce::FileBrowserComponent::saveMode|juce::FileBrowserComponent::warnAboutOverwriting):juce::FileBrowserComponent::openMode),[safe,saving,document](const juce::FileChooser& chooser){
            if(!safe)return;auto file=chooser.getResult();if(file!=juce::File{}){
                if(saving){if(!file.hasFileExtension("smteq"))safe->showPresetMessage("Use the .smteq extension");else safe->showPresetMessage(file.replaceWithText(document)?"EQ preset saved":"Unable to save EQ preset");}
                else{juce::FileInputStream input(file);if(!input.openedOk()||input.getTotalLength()>256*1024){safe->showPresetMessage("Unable to read EQ preset (256 KiB limit)");}
                    else{juce::MemoryBlock bytes;input.readIntoMemoryBlock(bytes,256*1024+1);eq::EQPresetState next;const auto result=bytes.getSize()==0||bytes.getSize()>256*1024?juce::Result::fail("Preset exceeds 256 KiB"):eq::decodeEQPreset(juce::String::fromUTF8(static_cast<const char*>(bytes.getData()),int(bytes.getSize())),next);if(result.wasOk())safe->loadPreset(next);else safe->showPresetMessage(result.getErrorMessage());}}
            }safe->presetChooser.reset();});
    }
    void timerCallback() override {if(isShowing()){const bool poll=telemetryNextTick;telemetryNextTick=!telemetryNextTick;refreshNow(poll);
        if(livePaint.running()&&perfNow()-lastPerfUpdate>=500.)updatePerformanceButton();
    }else{setMatchVisible(false);setInstanceVisible(false);telemetryNextTick=true;renderProfiler.breakCadence();livePaint.suspend();processor.setEQProgrammeEnabled(false);processor.selectEQSpectralDetail(eq::slotCount);spectrumValid=false;cancelSpectrumGrab();endGestures();hasLive=false;}}
    static float read(const std::atomic<float>* p,float fallback) noexcept {const auto v=p?p->load(std::memory_order_relaxed):fallback;return std::isfinite(v)?v:fallback;}
    void readControls() noexcept {
        controls.fixed.base.phase=read(phaseRaw,0);controls.budgetChoice=read(budgetRaw,0);
        for(unsigned i=0;i<eq::slotCount;++i){for(unsigned f=0;f<eq::fieldCount;++f)controls.fixed.base.bands[i][f]=read(raw[i][f],eq::hostFields[f].initial);for(unsigned f=0;f<eq::spFieldCount;++f)controls.fixed.spectral[i][f]=read(spRaw[i][f],eq::spFields[f].initial);controls.fixed.nodeModes[i]=read(nodeRaw[i],0.f);}
        for(unsigned f=0;f<eq::fixedFieldCount;++f)controls.fixed.global[f]=read(fixedRaw[f],eq::fixedFields[f].initial);
    }
    bool isDefaultField(unsigned i,unsigned f,float v) const noexcept {
        const auto* p=params[i][f];
        // APVTS normalisation can slightly change a default raw float.
        return v==eq::hostFields[f].initial||(p&&v==p->convertFrom0to1(p->getDefaultValue()));
    }
    bool bandOccupied(const eq::FixedHostControls& state,unsigned i) const noexcept {
        if(state.nodeModes[i]!=0.f)return true;
        for(unsigned f=0;f<eq::fieldCount;++f)if(!isDefaultField(i,f,state.base.bands[i][f]))return true;
        return false;
    }
    fineq::Selection visibleBands(const eq::FixedHostControls& state) const noexcept {
        fineq::Selection result;for(unsigned i=0;i<eq::slotCount;++i)if(bandOccupied(state,i))result.set(i);return result;
    }
    fineq::Selection visibleBands() const noexcept{return visibleBands(controls.fixed);}
    std::array<fineq::Node,eq::slotCount> visibleNodes() const noexcept {
        std::array<fineq::Node,eq::slotCount> result{};const auto visible=visibleBands();
        const EQGraphScale scale(rate);
        for(unsigned i=0;i<eq::slotCount;++i)if(visible[i]&&viewport.contains(scale.x(controls.fixed.base.bands[i][eq::hz]))){const auto p=node(i);result[i]={i,p.x,p.y};}return result;
    }
    void select(unsigned i){if(i>=eq::slotCount)return;endGestures();selected=i;selectionAnchor=i;graphSelection.reset();graphSelection.set(i);band.setSelectedId(static_cast<int>(i+1),juce::dontSendNotification);refreshNow();}
    bool gainShape() const noexcept {const auto v=controls.fixed.base.bands[selected][eq::shape];return v<=2||v==7||v==8;}
    void syncControls(){const auto& b=controls.fixed.base.bands[selected];shape.setSelectedId(static_cast<int>(std::clamp(b[eq::shape],0.f,9.f))+1,juce::dontSendNotification);enabled.setToggleState(b[eq::enabled]!=0,juce::dontSendNotification);
        bandMode.setSelectedId(1+static_cast<int>(fineq::mode(controls.fixed,selected)),juce::dontSendNotification);
        bandMode.setEnabled(bandOccupied(controls.fixed,selected));
        for(int i=1;i<=10;++i)shape.setItemEnabled(i,!((b[eq::dynamic]!=0||controls.fixed.nodeModes[selected]!=0.f)&&i>3)&&!(controls.fixed.base.phase==2&&i==10));
        gain.setEnabled(gainShape());frequency.setValue(b[eq::hz],juce::dontSendNotification);gain.setValue(b[eq::gain],juce::dontSendNotification);quality.setValue(b[eq::q],juce::dontSendNotification);
        const bool spectral=controls.fixed.nodeModes[selected]!=0.f;const double maxRange=spectral?0.:30.;
        if(rangeControl.getMaximum()!=maxRange){end(eq::range);rangeControl.setRange(-30.,maxRange,.1);}
        rangeControl.setTitle(spectral?"Spectral depth":"Dynamic range");rangeControl.setTooltip(spectral?"Depth":"Range");rangeControl.setValue(b[eq::range],juce::dontSendNotification);
        const bool even=b[eq::shape]==5.f||b[eq::shape]==6.f;
        const double lo=even?2.:1.,step=even?2.:b[eq::shape]==9.f?1.:.5;
        if(orderControl.getMinimum()!=lo||orderControl.getInterval()!=step){end(eq::order);orderControl.setRange(lo,16.,step);orderControl.setNumDecimalPlacesToDisplay(step<1.?1:0);}
        orderControl.setValue(b[eq::order],juce::dontSendNotification);}
    void setupSlider(juce::Slider& s,unsigned f,const char* name,const char* suffix,double lo,double hi,double step,double initial){s.setTitle(name);s.setComponentID("eq_edit_"+juce::String(eq::hostFields[f].id));s.setTooltip(name);s.setSliderStyle(juce::Slider::LinearHorizontal);s.setTextBoxStyle(juce::Slider::TextBoxRight,false,72,22);s.setRange(lo,hi,step);s.setNumDecimalPlacesToDisplay(f==eq::q?2:1);if(f!=eq::gain&&f!=eq::range&&f!=eq::order)s.setSkewFactorFromMidPoint(initial);s.setTextValueSuffix(suffix);s.setDoubleClickReturnValue(true,initial);
        s.onDragStart=[this,f]{begin(f);};s.onDragEnd=[this,f]{end(f);refreshFloating();};s.onValueChange=[this,&s,f]{auto v=static_cast<float>(s.getValue());if(f==eq::range){if(!hasRangeControl()){syncControls();return;}if(controls.fixed.nodeModes[selected]!=0.f)v=std::min(v,0.f);}if(f==eq::order){float canonical=0.f;if(!hasOrderControl()||!inspectorValue(controls.fixed,{EQEditScope::band,eq::order},selected,0,channels,v,canonical)){syncControls();return;}v=canonical;}if(f==eq::hz)v=std::min(v,static_cast<float>(EQGraphScale(rate).topHz));if(gestures[f])write(f,v);else writeComplete(f,v);refreshNow();};}
    void begin(unsigned f){if(!gestures[f])if(auto* p=params[selected][f]){p->beginChangeGesture();gestures[f]=p;}}
    void end(unsigned f){if(auto* p=gestures[f]){p->endChangeGesture();gestures[f]=nullptr;}}
    void endGestures(){bandDragCursor.reset();setIslandOpacity(1.f);cancelSketch();grabClick=false;grabDrag.reset();processor.stopBandSolo();inspector.endGestures();for(unsigned f=0;f<eq::fieldCount;++f)end(f);pendingClick=false;rectangleActive=false;pendingNode=fineq::noSlot;if(groupDrag){eq::EQPresetState current;if(!eq::captureEQPreset(processor.apvts,current)||!samePreset(current,groupDrag->expected))processor.parameterHistory.invalidate();for(auto* param:groupDrag->hostGestures)param->endChangeGesture();groupDrag.reset();}rulerActive=false;}
    void write(unsigned f,float v){if(auto* p=gestures[f])p->setValueNotifyingHost(p->convertTo0to1(v));}
    void writeComplete(unsigned f,float v){const bool own=!gestures[f];begin(f);write(f,v);if(own)end(f);}
    juce::Rectangle<float> frequencyRuler() const noexcept {return graph.isEmpty()?juce::Rectangle<float>{}:juce::Rectangle<float>(graph.getX(),graph.getBottom(),graph.getWidth(),14.f);}
    void updateRuler(juce::Point<float> p){
        if(graph.isEmpty())return;
        auto next=rulerBase;
        if(next.gesture(double(rulerStart.x-graph.getX())/graph.getWidth(),double(p.x-rulerStart.x)/graph.getWidth(),double(p.y-rulerStart.y)/graph.getHeight())){viewport=next;repaint();}
    }
    float graphX(double full) const noexcept{return graph.getX()+graph.getWidth()*static_cast<float>(viewport.toView(full));}
    juce::Point<float> node(unsigned i) const noexcept {const auto& b=controls.fixed.base.bands[i];EQGraphScale scale(rate);const bool g=b[eq::shape]<=2||b[eq::shape]==7||b[eq::shape]==8;return {graphX(scale.x(b[eq::hz])),graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::nodeY(g?b[eq::gain]:0,verticalDb))};}
    static juce::Colour colour(unsigned i){return juce::Colour::fromHSV(std::fmod(.52f+.618034f*static_cast<float>(i),1.f),.7f,.92f,1.f);}
    void updateEffective(bool changed){
        const bool dynamic=std::any_of(snapshot.dynamic.begin(),snapshot.dynamic.end(),[](const auto& d){return d.active;});
        const bool allowed=hasCurrentCurve()&&hasLiveDisplay()&&(dynamic||fineq::spectralDisplayAvailable(snapshot));
        if(changed||allowed!=effectiveAllowed||(allowed&&(snapshot.bankRevision!=effectiveBank||snapshot.sampleClock<effectiveRequestedClock))){
            ++effectiveGeneration;effectiveCurve.valid=false;effectiveRequestedClock=0;
        }
        effectiveAllowed=allowed;
        if(allowed&&snapshot.sampleClock!=effectiveRequestedClock){
            fineq::EffectiveRequest request;
            if(eq::decodeUnifiedHostControls(controls.fixed,rate,channels,request.config)){
                request.snapshot=snapshot;request.left=curve.left;request.right=curve.right;request.generation=effectiveGeneration;
                effectiveWorker.request(request);effectiveRequestedClock=snapshot.sampleClock;effectiveBank=snapshot.bankRevision;
            }
        }
        fineq::EffectiveResult next;
        if(effectiveWorker.read(next)&&allowed&&next.generation==effectiveGeneration&&next.bankRevision==snapshot.bankRevision)
        {effectiveCurve=std::move(next);effectivePathsReady=false;}
    }
    void drawEffective(juce::Graphics& g){
        const auto timing=renderProfiler.effectiveDrawing();
        renderProfiler.effectivePath(effectivePathsReady);
        if(!effectivePathsReady){
            effectiveLeftPath.clear();effectiveRightPath.clear();effectiveDifferent=false;
            for(unsigned i=0;i<effectiveCurve.count;++i){
                const auto& p=effectiveCurve.points[i];const auto x=graphX(p.x);
                const auto yl=graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(p.left,verticalDb));
                const auto yr=graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(p.right,verticalDb));
                if(i==0){effectiveLeftPath.startNewSubPath(x,yl);effectiveRightPath.startNewSubPath(x,yr);}
                else{effectiveLeftPath.lineTo(x,yl);effectiveRightPath.lineTo(x,yr);}
                effectiveDifferent|=std::abs(p.left-p.right)>1.e-4f;
            }
            effectivePathsReady=true;
        }
        g.setColour(juce::Colour(0xfff0d384));g.strokePath(effectiveLeftPath,juce::PathStrokeType(2.f));
        if(effectiveCurve.channels==2&&effectiveDifferent){g.setColour(juce::Colour(0xffc7b5ee));g.strokePath(effectiveRightPath,juce::PathStrokeType(1.5f));}
    }
    void drawSpectralBandTrace(juce::Graphics& g,const std::array<float,eq::SpectralTelemetrySnapshot::maxBins>& cuts,unsigned bins,bool target){
        const auto timing=renderProfiler.spectralDrawing();
        if(bins<2||bins>cuts.size()||selected>=eq::slotCount)return;
        auto& entry=spectralPaths[target?0u:1u];
        const bool hit=entry.ready&&entry.slot==selected&&entry.bins==bins&&
            std::equal(cuts.begin(),cuts.begin()+bins,entry.cuts.begin());
        renderProfiler.spectralPath(hit);
        if(!hit){
            entry.ready=false;entry.fill.clear();entry.trace.clear();
            fineq::SpectralRibbon<eq::SpectralTelemetrySnapshot::maxBins+2> ribbon;
            const auto y=[&](double db){return graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(db,verticalDb));};
            const bool ok=fineq::visitSpectralTrace(cuts,bins,rate,curve.bands[selected],viewport,
                [&](double x,double base,double actual){
                    ribbon.append(graph.getX()+graph.getWidth()*static_cast<float>(x),y(base),y(actual));
                });
            if(!ok||!ribbon.usable())return;
            const auto emit=[](juce::Path& path,float x,float y,bool first){
                if(first)path.startNewSubPath(x,y);else path.lineTo(x,y);
            };
            ribbon.visitFill([&](float x,float yy,bool first){emit(entry.fill,x,yy,first);});
            entry.fill.closeSubPath();
            juce::Path trace;
            ribbon.visitTrace([&](float x,float yy,bool first){emit(trace,x,yy,first);});
            if(target){
                const float dash[]{4.f,3.f};
                juce::PathStrokeType(1.f).createDashedStroke(entry.trace,trace,dash,2);
            }else entry.trace=std::move(trace);
            std::copy_n(cuts.begin(),bins,entry.cuts.begin());entry.slot=selected;entry.bins=bins;entry.ready=true;
        }
        const auto c=colour(selected);g.setColour(c.withAlpha(target?.08f:.25f));g.fillPath(entry.fill);
        if(target){g.setColour(c.withAlpha(.72f));g.fillPath(entry.trace);}
        else{g.setColour(c.brighter(.22f));g.strokePath(entry.trace,juce::PathStrokeType(1.5f));}
    }
    void drawDynamicArea(juce::Graphics& g,unsigned slot,juce::Colour c,bool selected){
        const auto timing=renderProfiler.bandDrawing();
        auto& entry=dynamicPaths[slot];
        renderProfiler.path(entry.ready);
        if(!entry.ready){
        entry.fill.clear();entry.outline.clear();entry.ready=true;
        const auto& base=curve.bands[slot];const auto& endpoint=curve.dynamicEndpoint[slot];
        std::array<float,EQGraphResult::points> delta{};
        for(unsigned i=0;i<delta.size();++i)delta[i]=endpoint[i]-base[i];
        const auto data=fineq::visibleCurve(delta,viewport);if(!data.valid||!data.nonzero)return;
        const auto x=[&](std::size_t i){return graph.getX()+graph.getWidth()*static_cast<float>(data.points[i].x);};
        const auto baseAt=[&](std::size_t i){const double index=viewport.toFull(data.points[i].x)*(base.size()-1);
            const auto k=std::min(base.size()-2,static_cast<std::size_t>(index));return double(base[k])+(index-k)*(double(base[k+1])-base[k]);};
        const auto y=[&](double db){return graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(db,verticalDb));};
        // Explicit crossings in delta ensure the upper/lower boundaries meet
        // without crossing each other, even with sign changes from rounding.
        auto& fill=entry.fill;
        for(std::size_t i=0;i<data.count;++i){const float px=x(i),py=y(baseAt(i)+std::max(0.,data.points[i].db));if(i==0)fill.startNewSubPath(px,py);else fill.lineTo(px,py);}
        for(std::size_t i=data.count;i-->0;)fill.lineTo(x(i),y(baseAt(i)+std::min(0.,data.points[i].db)));
        fill.closeSubPath();
        for(unsigned i=0;i<endpoint.size();++i){const auto px=graphX(double(i)/double(endpoint.size()-1)),py=y(endpoint[i]);if(i==0)entry.outline.startNewSubPath(px,py);else entry.outline.lineTo(px,py);}
        }
        if(entry.outline.isEmpty())return;
        g.setColour(c.withAlpha(selected?.20f:.08f));g.fillPath(entry.fill);
        g.setColour(c.withAlpha(selected?.72f:.34f));g.strokePath(entry.outline,juce::PathStrokeType(1.f));
    }
    // Message-thread-only vector cache: no raster scaling artefacts on HiDPI.
    struct GridTick {bool vertical,axis;int position;juce::String label;juce::Rectangle<int> labelBounds;};
    enum class CurveRole : unsigned {combinedCut,liveDynamic,baseLeft,baseRight,count};
    struct CurvePath {
        juce::Path path;
        std::array<float,EQGraphResult::points> values{};
        bool ready=false;
    };
    struct NodeDrawGeometry {juce::Point<float> centre;juce::Path arrow;bool visible=false;};
    void drawCachedText(fineq::TextLayoutCache& entry,juce::Graphics& g,const juce::String& text,
                        juce::Rectangle<float> area,juce::Justification align,bool fitted=false){
        if(!benchmarkCachedText){
            if(fitted)g.drawFittedText(text,area.getSmallestIntegerContainer(),align,1);
            else g.drawText(text,area,align);
            return;
        }
        if(const auto hit=entry.draw(g,text,area,align,fitted))renderProfiler.textLayout(*hit);
    }
    void drawNodes(juce::Graphics& g,const EQGraphScale& scale){
        // Take one live spectral visibility decision per node pass. The
        // geometry keys exclude colour/selection/live attenuation; those are
        // still read for each draw, never cached in the shape.
        const bool liveSpectral=hasLiveSpectralDisplay();
        for(unsigned i=0;i<eq::slotCount;++i){
            if(!bandOccupied(controls.fixed,i))continue;
            const auto& b=controls.fixed.base.bands[i];
            auto& cache=nodeGeometry[i];
            const NodeDrawGeometry* geometry=nullptr;
            const bool on=b[eq::enabled]!=0.f;
            const auto c=colour(i);
            {
                const auto timing=renderProfiler.nodeShapes();
                const std::array<float,3> key{b[eq::hz],b[eq::gain],b[eq::shape]};
                const bool hit=cache.update(key,[&]{
                    NodeDrawGeometry result;result.visible=viewport.contains(scale.x(b[eq::hz]));
                    if(!result.visible)return result;
                    result.centre=node(i);
                    if(fineq::hasGain(b[eq::shape])&&std::abs(b[eq::gain])>verticalDb){
                        const auto pt=result.centre;const float sign=b[eq::gain]>0.f?1.f:-1.f;
                        result.arrow.addTriangle(pt.x,pt.y+sign*10.f,pt.x-4.f,pt.y+sign*17.f,pt.x+4.f,pt.y+sign*17.f);
                    }
                    return result;
                });
                renderProfiler.nodeGeometryPath(hit);
                geometry=&cache.get();
                if(!geometry->visible)continue;
                const auto pt=geometry->centre;
                g.setColour(on?c:theme::track);g.fillEllipse(pt.x-8,pt.y-8,16,16);
                g.setColour(graphSelection[i]?theme::text:c);g.drawEllipse(pt.x-8,pt.y-8,16,16,graphSelection[i]?2.f:1.f);
                if(controls.fixed.nodeModes[i]!=0.f){
                    const bool active=liveSpectral&&snapshot.spectralNodeActive[i]&&on;
                    g.setColour(juce::Colours::orange.withAlpha(active?1.f:.55f));
                    g.drawEllipse(pt.x-11,pt.y-11,22,22,active?2.f:1.f);
                }
            }
            {
                const auto timing=renderProfiler.nodeText();
                const auto pt=geometry->centre;g.setColour(theme::text);
                drawCachedText(nodeText[i],g,nodeNumbers[i],juce::Rectangle<float>(pt.x-8,pt.y-8,16,16),juce::Justification::centred);
            }
            if(!geometry->arrow.isEmpty()){
                const auto timing=renderProfiler.nodeShapes();
                g.setColour(c);g.fillPath(geometry->arrow);
            }
        }
    }
    struct BandPaths {juce::Path fill,outline;bool ready=false;};
    struct SpectralPaths {
        juce::Path fill,trace;
        std::array<float,eq::SpectralTelemetrySnapshot::maxBins> cuts{};
        unsigned slot=eq::slotCount,bins=0;bool ready=false;
    };
    void invalidateBandGeometry(){
        for(auto& entry:bandPaths)entry.ready=false;
        for(auto& entry:dynamicPaths)entry.ready=false;
        for(auto& entry:spectralPaths)entry.ready=false;
    }
    void prepareRenderCache(){
        const bool hit=cacheGraph==graph&&cacheRate==rate&&cacheStart==viewport.start()&&cacheSpan==viewport.span()&&cacheVertical==verticalDb;
        renderProfiler.grid(hit);if(hit)return;
        cacheGraph=graph;cacheRate=rate;cacheStart=viewport.start();cacheSpan=viewport.span();cacheVertical=verticalDb;
        invalidateBandGeometry();effectivePathsReady=false;
        for(auto& entry:curvePaths)entry.ready=false;
        for(auto& entry:nodeGeometry)entry.invalidate();
        gridTicks.clear();
        const EQGraphScale scale(rate);
        float lastLabel=graph.getX()-100.f;
        for(double decade:{10.,100.,1000.,10000.})for(int multiple=1;multiple<=9;++multiple){
            const double f=decade*multiple;if(f>scale.topHz)break;
            if(viewport.span()>.5&&multiple!=1&&multiple!=2&&multiple!=5&&f!=30000.)continue;
            const auto full=scale.x(f);if(!viewport.contains(full))continue;
            const auto x=graphX(full);GridTick tick{true,false,static_cast<int>(x),{},{}};
            if(x-lastLabel>=36.f){tick.label=f>=1000?juce::String(f/1000.,f<10000&&multiple!=1?1:0)+"k":juce::String(f,0);tick.labelBounds={static_cast<int>(x)-17,static_cast<int>(graph.getBottom())+1,34,14};lastLabel=x;}
            gridTicks.push_back(std::move(tick));
        }
        for(int db=-int(verticalDb);db<=int(verticalDb);db+=fineq::VerticalRange::tickStep(verticalDb)){
            const auto y=graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(db,verticalDb));
            gridTicks.push_back({false,db==0,static_cast<int>(y),juce::String(db),{static_cast<int>(graph.getX())-30,static_cast<int>(y)-7,26,14}});
        }
    }
    void drawBandArea(juce::Graphics& g,unsigned slot,juce::Colour c,float alpha,bool selected){
        const auto timing=renderProfiler.bandDrawing();
        auto& entry=bandPaths[slot];
        renderProfiler.path(entry.ready);
        if(!entry.ready){
        entry.fill.clear();entry.outline.clear();entry.ready=true;
        const auto data=fineq::visibleCurve(curve.bands[slot],viewport);if(!data.valid||!data.nonzero)return;
        const float zero=graph.getCentreY();
        const auto x=[&](std::size_t i){return graph.getX()+graph.getWidth()*static_cast<float>(data.points[i].x);};
        const auto y=[&](std::size_t i){return graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(data.points[i].db,verticalDb));};
        auto& fill=entry.fill;auto& outline=entry.outline;
        outline.startNewSubPath(x(0),y(0));
        bool open=false;
        for(std::size_t i=0;i<data.count;++i){
            if(i)outline.lineTo(x(i),y(i));
            if(!open&&data.points[i].db!=0.){
                const auto first=i&&data.points[i-1].db==0.?i-1:i;
                fill.startNewSubPath(x(first),zero);open=true;
            }
            if(open){
                fill.lineTo(x(i),y(i));
                if(data.points[i].db==0.||i+1==data.count){fill.lineTo(x(i),zero);fill.closeSubPath();open=false;}
            }
        }
        }
        if(entry.outline.isEmpty())return;
        g.setColour(c.withAlpha(alpha*(selected?.24f:.12f)));g.fillPath(entry.fill);
        g.setColour(c.withAlpha(alpha*(selected?.95f:.48f)));g.strokePath(entry.outline,juce::PathStrokeType(selected?1.7f:1.f));
    }
    void drawCurve(juce::Graphics& g,CurveRole role,const std::array<float,EQGraphResult::points>& v,juce::Colour c,float width){
        auto& entry=curvePaths[static_cast<unsigned>(role)];
        const bool hit=entry.ready&&entry.values==v;
        renderProfiler.curvePath(hit);
        if(!hit){
            entry.path.clear();
            for(unsigned i=0;i<v.size();++i){
                const auto x=graphX(double(i)/double(v.size()-1));
                const auto y=graph.getY()+graph.getHeight()*static_cast<float>(fineq::VerticalRange::y(v[i],verticalDb));
                if(i==0)entry.path.startNewSubPath(x,y);else entry.path.lineTo(x,y);
            }
            entry.values=v;entry.ready=true;
        }
        // Keep backend-dependent stroking unchanged (including HiDPI).
        g.setColour(c);g.strokePath(entry.path,juce::PathStrokeType(width));
    }
    void drawSpectrum(juce::Graphics& g,const std::array<float,EQSpectrumResult::points>& data,juce::Colour c,float fillAlpha,float lineAlpha){
        const auto timing=renderProfiler.spectrumDrawing();
        const auto visible=fineq::visibleCurve(data,viewport);if(!visible.valid||visible.count<2)return;
        juce::Path trace;
        for(std::size_t i=0;i<visible.count;++i){
            const auto& p=visible.points[i];const float x=graph.getX()+graph.getWidth()*static_cast<float>(p.x),
                y=graph.getY()+graph.getHeight()*static_cast<float>(fineq::analyzerY(p.db));
            if(i==0)trace.startNewSubPath(x,y);else trace.lineTo(x,y);
        }
        auto area=trace;area.lineTo(graph.getRight(),graph.getBottom());area.lineTo(graph.getX(),graph.getBottom());area.closeSubPath();
        g.setGradientFill(juce::ColourGradient(c.withAlpha(fillAlpha),graph.getTopLeft(),c.withAlpha(.025f),graph.getBottomLeft(),false));
        g.fillPath(area);g.setColour(c.withAlpha(lineAlpha));g.strokePath(trace,juce::PathStrokeType(1.f));
    }
    SynthCatProcessor& processor;
    std::array<std::array<std::atomic<float>*,eq::fieldCount>,eq::slotCount> raw{};
    std::array<std::array<Param*,eq::fieldCount>,eq::slotCount> params{};
    std::array<std::array<std::atomic<float>*,eq::spFieldCount>,eq::slotCount> spRaw{};
    std::array<std::atomic<float>*,eq::slotCount> nodeRaw{};
    std::array<std::atomic<float>*,eq::fixedFieldCount> fixedRaw{};std::atomic<float>* phaseRaw=nullptr,*budgetRaw=nullptr;
    std::array<Param*,eq::fieldCount> gestures{};
    juce::Image fineqLogo;juce::Rectangle<int> logoBounds;juce::Label branding;
    eq::EQPresetFavourites favourites{eq::EQPresetFavourites::defaultFile()};int currentFactoryId=0,navigationId=0;std::optional<eq::EQPresetState> factoryReference;std::array<std::optional<CompareSlot>,2> comparison;unsigned activeCompare=0;
    IslandSurface island;
    std::optional<juce::Point<int>> islandPosition;
    std::optional<juce::Point<float>> bandDragCursor;
    float islandOpacity=1.f;
    bool floatingRequested=true,floatingActive=false;
    juce::Rectangle<int> dockSelectBounds,dockValuesBounds;
    bool telemetryNextTick=true;
    juce::TextButton advanced{"Advanced"},floatControls{"Float"},solo{"Solo"},grab{"Grab"};
    struct GrabDrag {std::size_t index=0;eq::EQPresetState expected;juce::Rectangle<float> graph;double range=30.,start=0.,span=1.,gainDb=0.;};
    std::optional<GrabDrag> grabDrag;juce::Point<float> grabStart;
    std::optional<EQSpectrumResult> grabFrame;bool grabOutput=false,grabClick=false;
    juce::TextButton matchButton{"EQ Match"};FineQMatchPanel matchPanel;
    juce::TextButton instanceButton{"Instances"};FineQInstancePanel instancePanel;
    juce::TextButton sketch{"Sketch"};SketchStage sketchStage=SketchStage::idle;
    fineq::SketchStroke sketchStroke;fineq::SketchFit sketchFit;
    std::unique_ptr<fineq::SketchWorker> sketchWorker;
    eq::EQPresetState sketchBefore;eq::HostControls sketchDefaults;
    std::size_t sketchLimit=0;std::uint64_t sketchTicket=0;double sketchRate=0.;unsigned sketchChannels=0;
    juce::TextButton previousPreset{"<"},nextPreset{">"},favourite{"Fav"},onlyFavourites{"Faves"},compareA{"A"},compareB{"B"},copyCompare{"Copy"};
    juce::TextEditor presetSearch;juce::ComboBox presetChoice;juce::TextButton savePreset{"Save"},openPreset{"Open"};
    std::unique_ptr<juce::FileChooser> presetChooser;juce::String presetMessage;std::chrono::steady_clock::time_point presetMessageTime{};
    juce::ComboBox band,bandMode,budget,spectrumChoice,verticalRange;HostComboBox shape,phase;juce::ToggleButton cuts{"Spectral cuts"};HostToggleButton enabled{"Enabled"},bypass{"Bypass"};HostSlider frequency,gain,quality,rangeControl,orderControl;juce::Label status;
    std::unique_ptr<APVTS::ComboBoxAttachment> phaseAttach,budgetAttach;std::unique_ptr<APVTS::ButtonAttachment> bypassAttach;
    EQInspector inspector;
    EQSpectrumWorker spectrumWorker;eq::EQProgrammeFrame programmeFrame;EQSpectrumResult spectrum;fineq::AnalyzerDisplay analyzerDisplay;fineq::AnalyzerMotion analyzerMotion;bool spectrumValid=false;std::chrono::steady_clock::time_point lastSpectrum{};
    static double perfNow() noexcept {
        return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
    class LivePaintScope {
    public:
        LivePaintScope(fineq::LivePaintMonitor& m,bool enabled) noexcept:monitor(enabled&&m.begin(perfNow())?&m:nullptr){}
        ~LivePaintScope(){if(monitor)monitor->end(perfNow());}
        LivePaintScope(const LivePaintScope&)=delete;LivePaintScope& operator=(const LivePaintScope&)=delete;
    private:fineq::LivePaintMonitor* monitor;
    };
    void updatePerformanceButton(){
        lastPerfUpdate=perfNow();
        const auto r=livePaint.report(lastPerfUpdate);
        const auto name=r.active?(r.recent&&r.interval.count?"P "+juce::String(r.cadence,0):juce::String("P --")):juce::String("Perf");
        if(perfButton.getButtonText()!=name)perfButton.setButtonText(name);
        perfButton.setTooltip(r.active?performanceCaptureReport():juce::String("Start or copy a graph paint diagnostic. Not display FPS."));
    }
    void showPerformanceMenu(){
        juce::PopupMenu menu;
        const bool active=livePaint.running();
        menu.addItem(1,active?"Reset capture":"Start capture");
        menu.addItem(2,"Stop and copy report",active);
        menu.addItem(3,"Copy current report",active||performanceCaptureStats().totalPaints>0);
        auto safe=juce::Component::SafePointer<EQPanel>(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&perfButton),[safe](int result){
            if(auto* panel=safe.getComponent()){
                if(result==1)panel->startPerformanceCapture();
                if(result==2)panel->stopPerformanceCapture();
                if(result==2||result==3)juce::SystemClipboard::copyTextToClipboard(panel->performanceCaptureReport());
            }
        });
    }
    fineq::LivePaintMonitor livePaint;
    double lastPerfUpdate=0.;
    juce::TextButton perfButton{"Perf"};
    fineq::RenderProfiler renderProfiler;
    bool benchmarkCachedText=true;
    std::vector<GridTick> gridTicks;
    std::array<BandPaths,eq::slotCount> bandPaths,dynamicPaths;
    std::array<SpectralPaths,2> spectralPaths;
    std::array<CurvePath,static_cast<unsigned>(CurveRole::count)> curvePaths;
    std::array<fineq::ExactRenderCache<std::array<float,3>,NodeDrawGeometry>,eq::slotCount> nodeGeometry;
    std::array<juce::String,eq::slotCount> nodeNumbers;
    std::array<fineq::TextLayoutCache,eq::slotCount> nodeText;
    std::array<fineq::TextLayoutCache,6> axisText;
    std::array<fineq::TextLayoutCache,2> legendText;
    std::array<fineq::TextLayoutCache,5> dockText;
    juce::Path effectiveLeftPath,effectiveRightPath;
    bool effectivePathsReady=false,effectiveDifferent=false;
    juce::Rectangle<float> cacheGraph;
    double cacheRate=0.,cacheStart=-1.,cacheSpan=0.,cacheVertical=0.;
    Controls controls;EQGraphWorker worker;EQGraphResult curve;eq::EQDisplaySnapshot snapshot;juce::Rectangle<float> graph;
    std::array<float,EQGraphResult::points> liveDynamicCurve{};
    unsigned liveDynamicSlot=eq::slotCount;std::uint64_t liveDynamicRevision=0;
    double liveDynamicDb=0.;bool liveDynamicValid=false;
    std::chrono::steady_clock::time_point lastDisplay{};
    fineq::SpectralRangeCache spectralRange;
    fineq::EffectiveWorker effectiveWorker;
    fineq::EffectiveResult effectiveCurve;
    std::uint64_t effectiveGeneration=0,effectiveBank=0,effectiveRequestedClock=0;
    bool effectiveAllowed=false;
    std::uint64_t revision=0;double rate=48000.;unsigned channels=2,selected=0;bool requested=false,validRequest=false,hasLive=false;
    struct GroupDrag {
        eq::EQPresetState base,expected;fineq::Selection targets;fineq::Modifiers modifiers;
        std::vector<juce::RangedAudioParameter*> hostGestures;
        fineq::DragAxis axis=fineq::DragAxis::both;bool axisLocked=false;
        double rate=48000.,viewSpan=1.,verticalDb=30.;unsigned channels=2;std::chrono::steady_clock::time_point lastWrite{};
    };
    inline static constexpr std::array<double,4> verticalChoices{3.,6.,12.,30.};
    double verticalDb=30.;
    fineq::Viewport viewport,rulerBase;bool rulerActive=false;juce::Point<float> rulerStart;
    std::optional<GroupDrag> groupDrag;unsigned pendingNode=fineq::noSlot;
    fineq::Selection graphSelection;unsigned selectionAnchor=fineq::noSlot;
    bool pendingClick=false,lastClickCreated=false,rectangleActive=false;
    juce::Point<float> clickPosition,lastCreatePosition,rectangleEnd;fineq::Modifiers clickModifiers{};int clickCount=0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(EQPanel)
};
}
