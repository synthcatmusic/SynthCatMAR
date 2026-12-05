#pragma once
#include "../Components/HostParameterControl.h"
#include "../../PluginProcessor.h"
#include "../Theme/Colours.h"
#include "../../DSP/Dynamics/CompressorPresets.h"
#include "CompressorHistoryView.h"
#include "CompressorPlotCache.h"
#include "CompressorPreviewCache.h"
#include "CompressorGraphEdit.h"
#include <array>
#include <limits>

namespace synthcat::gui
{
class CompressorPanel final : public juce::Component, private juce::Timer
{
public:
    explicit CompressorPanel(SynthCatProcessor& p): processor(p)
    {
        setComponentID("compressor_panel");
        bypass.setComponentID(params::id::compressorBypass);
        bypass.setTooltip("Warm bypass. Wet GR is internal, not audible output.");
        detector.setComponentID(params::id::compressorDetector);
        detector.addItem("Peak",1); detector.addItem("RMS",2);
        detector.setTooltip("Peak or RMS detector (30 ms power time constant).");
        sourceSelector.setComponentID(params::id::compressorDetectorSource);
        sourceSelector.addItem("Internal",1); sourceSelector.addItem("Pre",2); sourceSelector.addItem("External",3);
        sourceSelector.setTooltip("Detector: local input, SMT input before gain, or external sidechain. Unavailable samples fall back to local input; enabled silent bus is valid silence.");
        addAndMakeVisible(sourceSelector);
        styleSelector.setComponentID(params::id::compressorStyle);
        for(std::size_t i=0;i<dynamics::compressorStyleNames.size();++i)
            styleSelector.addItem(dynamics::compressorStyleNames[i],static_cast<int>(i+1));
        styleSelector.setTooltip("Compression style: original dynamic models, not analogue circuit emulations. Ratio and timing are reference settings outside Digital.");
        addAndMakeVisible(styleSelector);
        styleAttachment=std::make_unique<State::ComboBoxAttachment>(p.apvts,params::id::compressorStyle,styleSelector);
        addAndMakeVisible(bypass); addAndMakeVisible(detector);
        bypassAttachment=std::make_unique<State::ButtonAttachment>(p.apvts,params::id::compressorBypass,bypass);
        detectorAttachment=std::make_unique<State::ComboBoxAttachment>(p.apvts,params::id::compressorDetector,detector);
        sourceAttachment=std::make_unique<State::ComboBoxAttachment>(p.apvts,params::id::compressorDetectorSource,sourceSelector);
        const std::array<const char*,2> enables{params::id::compressorScHpEnabled,params::id::compressorScLpEnabled};
        const std::array<const char*,2> frequencies{params::id::compressorScHpHz,params::id::compressorScLpHz};
        for(std::size_t i=0;i<2;++i){
            scEnable[i].setComponentID(enables[i]);scEnable[i].setButtonText(i==0?"HP":"LP");
            scEnable[i].setTooltip(i==0?"Sidechain high-pass, 12 dB/oct":"Sidechain low-pass, 12 dB/oct");
            scFrequency[i].setComponentID(frequencies[i]);scFrequency[i].setSliderStyle(juce::Slider::LinearHorizontal);
            scFrequency[i].setTextBoxStyle(juce::Slider::TextBoxRight,false,69,20);
            scFrequency[i].setTooltip("Detector key only. Effective cutoff limited to 0.45 x sample rate.");
            addAndMakeVisible(scEnable[i]);addAndMakeVisible(scFrequency[i]);
            scEnableAttachment[i]=std::make_unique<State::ButtonAttachment>(p.apvts,enables[i],scEnable[i]);
            scFrequencyAttachment[i]=std::make_unique<State::SliderAttachment>(p.apvts,frequencies[i],scFrequency[i]);
            scFrequency[i].setSkewFactorFromMidPoint(1000.);
            scFrequency[i].setTextValueSuffix(" Hz");
        }
        for(std::size_t i=0;i<ids.size();++i)
        {
            auto& k=knobs[i]; k.setComponentID(ids[i]); k.setName(names[i]); k.setTooltip(names[i]);
            k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle(juce::Slider::TextBoxRight,false,60,21);
            k.setColour(juce::Slider::textBoxTextColourId,theme::text);
            k.setColour(juce::Slider::textBoxBackgroundColourId,theme::background.withAlpha(.65f));
            k.setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
            k.setColour(juce::Slider::textBoxHighlightColourId,theme::electricBlue.withAlpha(.45f));
            k.setColour(juce::Slider::rotarySliderFillColourId,i==0?theme::warning:i==1?theme::electricBlue:theme::cyan);
            k.setRotaryParameters(juce::degreesToRadians(225.f),juce::degreesToRadians(495.f),true);
            auto& l=labels[i]; l.setText(names[i],juce::dontSendNotification);
            l.setJustificationType(juce::Justification::centred); l.setFont(juce::Font(juce::FontOptions(11.f)));
            l.setColour(juce::Label::textColourId,theme::textDim);
            l.setInterceptsMouseClicks(false,false); addAndMakeVisible(l); addAndMakeVisible(k);
            attachments[i]=std::make_unique<State::SliderAttachment>(p.apvts,ids[i],k);
            if(const auto* param=p.apvts.getParameter(ids[i])) k.setDoubleClickReturnValue(true,param->convertFrom0to1(param->getDefaultValue()));
        }
        autoReleaseButton.setComponentID(params::id::compressorAutoRelease);
        autoReleaseButton.setTooltip("Auto Release: programme-dependent recovery. Release sets the reference time (0.25x to 4x, bounded 1–5000 ms).");
        addAndMakeVisible(autoReleaseButton);
        autoReleaseAttachment=std::make_unique<State::ButtonAttachment>(p.apvts,params::id::compressorAutoRelease,autoReleaseButton);
        lookaheadControl.setComponentID(params::id::compressorLookahead);
        lookaheadControl.setSliderStyle(juce::Slider::LinearHorizontal);
        lookaheadControl.setTextBoxStyle(juce::Slider::TextBoxRight,false,60,20);
        lookaheadControl.setTooltip("Lookahead request (0–20 ms). Changes apply only when the host prepares MAR again, e.g. reload the plug-in. Not automatable.");
        addAndMakeVisible(lookaheadControl);
        lookaheadAttachment=std::make_unique<State::SliderAttachment>(p.apvts,params::id::compressorLookahead,lookaheadControl);
        lookaheadControl.setTextValueSuffix(" ms");
        lookaheadControl.setDoubleClickReturnValue(true,0.);
        historyButton.setComponentID("compressor_history_view");
        addAndMakeVisible(historyButton);
        historyButton.setTooltip("Switch between transfer curve and five-second sample-peak history.");
        historyButton.onClick=[this]{
            endCurveEdit();showHistory=!showHistory; historyButton.setButtonText(showHistory?"CURVE":"HISTORY");
            freezeButton.setVisible(showHistory); timeScale.setVisible(showHistory); repaint(plotArea);
        };
        presetSelector.setComponentID("compressor_preset");
        presetSelector.addItem("Custom",customPresetId); presetSelector.setItemEnabled(customPresetId,false);
        int previousStyle=-2;
        for(std::size_t i=0;i<dynamics::compressorPresets.size();++i){
            const auto& preset=dynamics::compressorPresets[i];
            if(preset.style!=previousStyle){
                presetSelector.addSectionHeading(preset.style<0?"Response (keeps Style)":dynamics::compressorStyleNames[std::size_t(preset.style)]);
                previousStyle=preset.style;
            }
            presetSelector.addItem(preset.name,static_cast<int>(i+1));
        }
        presetSelector.setTooltip("Response presets preserve Style; named style presets select their model. All preserve makeup, link, sidechain, Auto Release, Lookahead and bypass.");
        presetSelector.onChange=[this]{applyPreset(presetSelector.getSelectedId());};
        addAndMakeVisible(presetSelector); refreshPreset(true);refreshCurve();
        freezeButton.setComponentID("compressor_history_freeze");
        freezeButton.setTooltip("Freeze only the history plot; audio and meters remain live.");
        freezeButton.onClick=[this]{
            if(historyView.isFrozen()) historyView.resume();
            else if(valid) historyView.freeze(history);
            freezeButton.setButtonText(historyView.isFrozen()?"RESUME":"FREEZE");
            repaint(plotArea);
        };
        timeScale.setComponentID("compressor_history_scale");
        timeScale.addItem("1 s",1); timeScale.addItem("2 s",2); timeScale.addItem("5 s",5);
        timeScale.setSelectedId(5,juce::dontSendNotification);
        timeScale.onChange=[this]{historyView.setSeconds(timeScale.getSelectedId()); repaint(plotArea);};
        addChildComponent(freezeButton); addChildComponent(timeScale);
        setVisible(false);
    }
    ~CompressorPanel() override {stopTimer();endCurveEdit();}
    void visibilityChanged() override
    {
        if(isVisible()) { lastSequence=0; sawAdvance=false; refreshNow(); startTimerHz(30); }
        else { endCurveEdit();stopTimer(); valid=false; detectorValid=false; sawAdvance=false; }
    }
    int refreshIntervalMs() const noexcept {return isTimerRunning()?getTimerInterval():0;}
    bool hasLiveReduction() const noexcept {return valid;}
    bool hasLiveDetector() const noexcept {return detectorValid;}
    dynamics::CompressorDetectorTelemetry::Snapshot displayedDetector() const noexcept {return detectorSnapshot;}
    dynamics::CompressorTelemetry::Snapshot displayedReduction() const noexcept {return snapshot;}
    bool isHistoryFrozen() const noexcept {return historyView.isFrozen();}
    std::uint64_t displayedHistoryEnd() const noexcept {return historyView.display(history).end;}
    std::uint64_t liveHistoryEnd() const noexcept {return history.end;}
    int historySeconds() const noexcept {return historyView.getSeconds();}
    CompressorTransferModel::Point displayedTransfer(double inputDb) const noexcept {return transfer.at(inputDb);}
    std::uint64_t curvePreviewRevision() const noexcept {return curveSamples.revision();}
    std::uint64_t sidechainPreviewRevision() const noexcept {return sidechainPreview.revision();}
    using CurveField=compressorGraph::Field;
    juce::Rectangle<float> curveEditBounds() const noexcept {
        auto a=plotArea.reduced(8);a.removeFromTop(19);
        return a.withTrimmedLeft(30).withTrimmedBottom(17).withTrimmedRight(10).toFloat();
    }
    bool beginCurveEdit(CurveField field) {
        endCurveEdit();
        const auto bounds=curveEditBounds();
        const compressorGraph::Geometry geometry{bounds.getWidth(),bounds.getHeight()};
        const auto i=curveFieldIndex(field);
        if(!isVisible()||showHistory||!geometry.valid()||i>=3)return false;
        auto* p=processor.apvts.getParameter(ids[i]);if(!p)return false;
        curveDragField=field;curveDragGeometry=geometry;
        curveExpected=p->getValue();curveStart=p->convertFrom0to1(curveExpected);
        curveParameter=p;p->beginChangeGesture();repaint(plotArea);return true;
    }
    bool updateCurveEdit(double dx,double dy) {
        if(!curveParameter)return false;
        if(!std::isfinite(dx)||!std::isfinite(dy)||curveParameter->getValue()!=curveExpected){endCurveEdit();return false;}
        const float v=curveParameter->convertTo0to1(float(curveDragGeometry.drag(curveDragField,curveStart,dx,dy)));
        if(v!=curveExpected){
            curveParameter->setValueNotifyingHost(v);
            curveExpected=curveParameter->getValue();
        }
        refreshCurve();refreshPreset(false);repaint(plotArea);return true;
    }
    void endCurveEdit() {
        if(!curveParameter)return;
        auto* p=curveParameter;curveParameter=nullptr;curveDragField=CurveField::none;
        if(p->getValue()!=curveExpected)processor.parameterHistory.invalidate();
        p->endChangeGesture();repaint(plotArea);
    }
    bool curveEditActive() const noexcept {return curveParameter!=nullptr;}
    void mouseDown(const juce::MouseEvent& event) override {
        const auto field=curveHit(event.position);
        if(event.mods.isPopupMenu()){
            const auto i=curveFieldIndex(field);if(i<3)showHostParameterMenu(knobs[i]);return;
        }
        if(event.mods.isLeftButtonDown()&&beginCurveEdit(field))curveMouseStart=event.position;
    }
    void mouseDrag(const juce::MouseEvent& event) override {
        if(curveParameter){const auto d=event.position-curveMouseStart;updateCurveEdit(d.x,d.y);}
    }
    void mouseUp(const juce::MouseEvent&) override {endCurveEdit();}
    void mouseMove(const juce::MouseEvent& event) override {
        const auto field=curveHit(event.position);
        setMouseCursor(field==CurveField::ratio?juce::MouseCursor::UpDownResizeCursor:field==CurveField::none?juce::MouseCursor::NormalCursor:juce::MouseCursor::LeftRightResizeCursor);
    }
    void mouseExit(const juce::MouseEvent&) override {setMouseCursor(juce::MouseCursor::NormalCursor);}
    void mouseDoubleClick(const juce::MouseEvent& event) override {
        if(event.mods.isPopupMenu())return;
        const auto field=curveHit(event.position);
        if(!beginCurveEdit(field))return;
        curveParameter->setValueNotifyingHost(curveParameter->getDefaultValue());
        curveExpected=curveParameter->getValue();
        endCurveEdit();refreshCurve();refreshPreset(false);repaint(plotArea);
    }
    void refreshNow()
    {
        const auto now=juce::Time::getMillisecondCounterHiRes();
        dynamics::CompressorTelemetry::Snapshot next;
        if(processor.readCompressorTelemetry(next))
        {
            if(next.sequence!=lastSequence)
            {
                sawAdvance=lastSequence!=0 || sawAdvance;
                lastSequence=next.sequence;lastUpdate=now;
            }
            snapshot=next;valid=sawAdvance && now-lastUpdate<=500.;
        }
        else {valid=false;lastSequence=0;sawAdvance=false;snapshot={};}
        // Both mailboxes advance once per segment. Reject mismatched reads if
        // audio publishes between the two loads; the next refresh can recover.
        detectorValid=processor.readCompressorDetectorTelemetry(detectorSnapshot)&&valid&&detectorSnapshot.sequence==snapshot.sequence;
        if(!detectorValid)detectorSnapshot={};
        processor.readCompressorHistory(history,true);
        freezeButton.setEnabled(historyView.isFrozen() || (valid && history.count>0));
        refreshPreset(false);
        if(curveParameter&&curveParameter->getValue()!=curveExpected)endCurveEdit();
        refreshCurve();repaint();
    }
    void resized() override
    {
        endCurveEdit();
        auto a=getLocalBounds().reduced(12); auto top=a.removeFromTop(28);
        bypass.setBounds(top.removeFromRight(88)); detector.setBounds(top.removeFromRight(84).reduced(2,2));
        sourceSelector.setBounds(top.removeFromRight(100).reduced(2,2));
        styleSelector.setBounds(top.removeFromRight(juce::jmin(108,top.getWidth()/2)).reduced(2,2));
        titleArea=top; statusArea=a.removeFromTop(24); noteArea=a.removeFromBottom(22);
        presetSelector.setBounds(statusArea.removeFromRight(190).reduced(2,1));
        auto graph=a.removeFromTop(juce::roundToInt(a.getHeight()*(a.getHeight()<400?.40f:.46f)));
        grArea=graph.removeFromRight(160).reduced(4,0); plotArea=graph.reduced(3,0); a.removeFromTop(6);
        auto graphTools=plotArea.reduced(4,3).removeFromTop(20);
        historyButton.setBounds(graphTools.removeFromRight(62)); graphTools.removeFromRight(3);
        freezeButton.setBounds(graphTools.removeFromRight(63)); graphTools.removeFromRight(3);
        timeScale.setBounds(graphTools.removeFromRight(82));
        auto sc=a.removeFromTop(25);scLabelArea=sc.removeFromLeft(92);
        for(int i=0;i<2;++i){auto cell=sc.removeFromLeft(sc.getWidth()/(2-i)).reduced(2,1);scEnable[std::size_t(i)].setBounds(cell.removeFromLeft(38));scFrequency[std::size_t(i)].setBounds(cell);}
        auto la=a.removeFromTop(24);
        lookaheadLabelArea=la.removeFromLeft(78);
        lookaheadControl.setBounds(la.removeFromLeft(juce::jmin(180,la.getWidth()/2)).reduced(2,1));
        lookaheadStatusArea=la.reduced(3,0);
        a.removeFromTop(3);
        // Keep the knob face usable at the minimum editor height. At larger
        // sizes use the familiar centred vertical layout, with editable values.
        const bool stacked=a.getHeight()>=184;
        for(int row=0;row<2;++row)
        {
            auto strip=a.removeFromTop(row==0?a.getHeight()/2:a.getHeight());
            for(int col=0;col<4;++col)
            {
                auto cell=strip.removeFromLeft(strip.getWidth()/(4-col)).reduced(3,1);
                const auto i=static_cast<std::size_t>(row*4+col);
                controlTiles[i]=cell;
                cell=cell.reduced(5,2);
                auto label=cell.removeFromTop(15);
                if(i==5){
                    autoReleaseButton.setBounds(label.removeFromRight(35));
                    label.removeFromRight(2);
                }
                labels[i].setBounds(label);
                auto& knob=knobs[i];
                const auto position=stacked?juce::Slider::TextBoxBelow:juce::Slider::TextBoxRight;
                const int valueWidth=stacked?juce::jmin(78,cell.getWidth()):juce::jlimit(44,68,cell.getWidth()/2);
                if(knob.getTextBoxPosition()!=position||knob.getTextBoxWidth()!=valueWidth||knob.getTextBoxHeight()!=21)
                    knob.setTextBoxStyle(position,false,valueWidth,21);
                knob.setBounds(cell);
            }
        }
    }
    void paint(juce::Graphics& g) override
    {
        namespace t=synthcat::theme;
        g.setColour(t::panel);g.fillRoundedRectangle(getLocalBounds().toFloat(),8.f);
        g.setColour(t::panelEdge);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),8.f,1.f);
        g.setColour(t::text);g.setFont(juce::Font(juce::FontOptions(15.f).withStyle("Bold")));
        g.drawFittedText("COMPRESSOR",titleArea,juce::Justification::centredLeft,1);
        const bool global=read(params::id::globalBypass,0)>=.5, local=read(params::id::compressorBypass,1)>=.5, routing=processor.getChain().isTransitioning();
        g.setColour(global||local||routing?t::warning:t::textDim);g.setFont(juce::Font(juce::FontOptions(11.f)));
        g.drawFittedText(global?"GLOBAL BYPASS REQUESTED":local?"LOCAL BYPASS REQUESTED":routing?"ROUTING TRANSITION":"WET GR / BEFORE MIX",statusArea,juce::Justification::centredLeft,1);
        const auto lookahead=processor.compressorLookaheadStatus();
        const auto requested=read(params::id::compressorLookahead,0);
        const bool pending=lookahead.pending(requested);
        g.setColour(t::textDim);g.drawFittedText("LOOKAHEAD",lookaheadLabelArea,juce::Justification::centredLeft,1);
        g.setColour(pending?t::warning:t::textDim);
        const juce::String status=!lookahead.available()?juce::String("LA: awaiting host prepare"):
            juce::String("LA ")+juce::String(lookahead.milliseconds(),1)+" ms / "+juce::String(lookahead.samples)+" smp"+(pending?" | REPREPARE":"");
        g.drawFittedText(status,lookaheadStatusArea,juce::Justification::centredLeft,1);
        if(showHistory) drawHistory(g); else drawCurve(g);
        drawReduction(g);
        for(const auto& tile:controlTiles){
            g.setColour(t::backgroundHi);g.fillRoundedRectangle(tile.toFloat(),5.f);
            g.setColour(t::panelEdge);g.drawRoundedRectangle(tile.toFloat().reduced(.5f),5.f,1.f);
        }
        g.setColour(t::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));drawSidechainResponse(g);
        g.setColour(t::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
        if(showHistory)g.drawFittedText("IN / OUT: module peaks; GR: internal wet attenuation.",noteArea,juce::Justification::centredLeft,1);
        else {
            auto note=noteArea;
            const auto peak=detectorValid?juce::String(detectorSnapshot.peakDb,1):juce::String("--");
            const auto rms=detectorValid?juce::String(detectorSnapshot.rmsDb,1):juce::String("--");
            g.setColour(t::textDim);g.drawFittedText("KEY MAX",note.removeFromLeft(57),juce::Justification::centredLeft,1);
            g.setColour(detectorPeakColour());g.drawFittedText("P "+peak,note.removeFromLeft(66),juce::Justification::centredLeft,1);
            g.setColour(detectorRmsColour());g.drawFittedText("RMS "+rms,note.removeFromLeft(84),juce::Justification::centredLeft,1);
            g.setColour(t::textDim);g.drawFittedText("dBFS | Drag T/R/K | Static transfer",note,juce::Justification::centredLeft,1);
        }
    }
private:
    using State=juce::AudioProcessorValueTreeState;
    inline static constexpr std::array<const char*,8> ids{params::id::compressorThreshold,params::id::compressorRatio,params::id::compressorKnee,params::id::compressorMakeup,params::id::compressorAttack,params::id::compressorRelease,params::id::compressorMix,params::id::compressorStereoLink};
    inline static constexpr std::array<const char*,8> names{"THRESH dBFS","RATIO","KNEE dB","MAKEUP dB","ATTACK ms","RELEASE ms","MIX %","LINK %"};
    double read(const char* id,double fallback) const noexcept
    {
        const auto* p=processor.apvts.getRawParameterValue(id);const double v=p?p->load(std::memory_order_relaxed):fallback;
        return std::isfinite(v)?v:fallback;
    }
    static juce::Colour detectorPeakColour() noexcept {return juce::Colour(0xffd68af2);}
    static juce::Colour detectorRmsColour() noexcept {return juce::Colour(0xff82d9a3);}
    static std::size_t curveFieldIndex(CurveField f) noexcept {
        switch(f){case CurveField::threshold:return 0;case CurveField::ratio:return 1;case CurveField::knee:return 2;default:return 3;}
    }
    CurveField curveHit(juce::Point<float> pos) const noexcept {
        if(showHistory)return CurveField::none;
        const auto b=curveEditBounds();const compressorGraph::Geometry geometry{b.getWidth(),b.getHeight()};
        return geometry.hit({pos.x-b.getX(),pos.y-b.getY()},curveTarget[0],curveTarget[1],curveTarget[2]);
    }
    void refreshCurve(){
        const std::array<double,5> target{read(ids[0],-18),read(ids[1],2),read(ids[2],6),read(ids[3],0),read(ids[6],100)};
        const auto style=dynamics::compressorStyleFromChoice(read(params::id::compressorStyle,0));
        if(target!=curveTarget||style!=curveStyle){
            curveTarget=target;curveStyle=style;
            transfer.configure({target[0],target[1],target[2],10,100,0.,style},target[3],target[4]/100.);
            curveSamples.update(transfer);
        }
    }
    inline static constexpr int customPresetId=100;
    inline static constexpr std::array<const char*,7> presetIds{params::id::compressorThreshold,params::id::compressorRatio,params::id::compressorKnee,params::id::compressorAttack,params::id::compressorRelease,params::id::compressorMix,params::id::compressorDetector};
    void applyPreset(int id)
    {
        endCurveEdit();
        const auto* preset=dynamics::compressorPresetForId(id);
        if(!preset){refreshPreset(true);return;}
        std::array<juce::RangedAudioParameter*,7> parameters{};
        for(std::size_t i=0;i<parameters.size();++i) {
            parameters[i]=processor.apvts.getParameter(presetIds[i]);
            if(!parameters[i]){refreshPreset(true);return;}
        }
        auto* styleParam=preset->style>=0?processor.apvts.getParameter(params::id::compressorStyle):nullptr;
        if(preset->style>=0&&!styleParam){refreshPreset(true);return;}
        auto batch=processor.parameterHistory.batch();
        const auto write=[](juce::RangedAudioParameter* p,float raw){
            const auto v=p->convertTo0to1(raw);
            if(std::abs(p->getValue()-v)<1.e-7f)return;
            p->beginChangeGesture();p->setValueNotifyingHost(v);p->endChangeGesture();
        };
        for(std::size_t i=0;i<parameters.size();++i)write(parameters[i],preset->values[i]);
        if(styleParam)write(styleParam,float(preset->style));
        refreshPreset(true); refreshNow();
    }
    void refreshPreset(bool force)
    {
        // Do not overwrite a pending asynchronous ComboBox selection.
        if(!force && presetSelector.getSelectedId()!=lastReflectedPreset)return;
        std::array<float,7> values{};
        for(std::size_t i=0;i<values.size();++i)
            values[i]=static_cast<float>(read(presetIds[i],std::numeric_limits<double>::quiet_NaN()));
        const auto style=dynamics::compressorStyleFromChoice(read(params::id::compressorStyle,0));
        const int matched=dynamics::matchCompressorPreset(values,static_cast<int>(style));
        lastReflectedPreset=matched?matched:customPresetId;
        if(presetSelector.getSelectedId()!=lastReflectedPreset)
            presetSelector.setSelectedId(lastReflectedPreset,juce::dontSendNotification);
    }
    void timerCallback() override {if(isShowing())refreshNow();}
    void drawCurve(juce::Graphics& g)
    {
        namespace t=synthcat::theme;
        g.setColour(t::background);g.fillRoundedRectangle(plotArea.toFloat(),4.f);
        auto a=plotArea.reduced(8);auto title=a.removeFromTop(19);
        g.setColour(t::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
        title.removeFromRight(65); // history switch
        auto mixedLegend=title.removeFromRight(73);
        auto wetLegend=title.removeFromRight(37);
        g.setColour(t::electricBlue);g.drawFittedText("WET",wetLegend,juce::Justification::centred,1);
        g.setColour(t::cyan);g.drawFittedText("MIX+GAIN",mixedLegend,juce::Justification::centred,1);
        g.setColour(t::textDim);g.drawFittedText("STATIC / dBFS",title,juce::Justification::centredLeft,1);
        auto graph=curveEditBounds();
        if(graph.isEmpty())return;
        const auto px=[&](double db){return graph.getX()+graph.getWidth()*static_cast<float>((db+80.)/80.);};
        const auto py=[&](double db){return graph.getBottom()-graph.getHeight()*static_cast<float>((db+104.)/128.);};
        for(int db=-80;db<=0;db+=20)
        {
            const float x=px(db);
            g.setColour(t::panelEdge);g.drawVerticalLine(juce::roundToInt(x),graph.getY(),graph.getBottom());
            g.setColour(t::textDim);g.drawText(juce::String(db),juce::roundToInt(x)-12,juce::roundToInt(graph.getBottom())+3,24,12,juce::Justification::centred);
        }
        for(int db=-100;db<=20;db+=20)
        {
            const float y=py(db);
            g.setColour(db==0?t::textDim.withAlpha(.6f):t::panelEdge);
            g.drawHorizontalLine(juce::roundToInt(y),graph.getX(),graph.getRight());
            g.setColour(t::textDim);g.drawText(juce::String(db),juce::roundToInt(graph.getX())-29,juce::roundToInt(y)-5,25,11,juce::Justification::centredRight);
        }
        juce::Graphics::ScopedSaveState save(g);g.reduceClipRegion(graph.toNearestInt());
        g.setColour(t::textDim.withAlpha(.6f));g.drawLine(px(-80),py(-80),px(0),py(0));
        const auto threshold=std::clamp(curveTarget[0],-80.,0.);
        const auto halfKnee=std::clamp(curveTarget[2],0.,24.)*.5;
        const auto kneeLeft=px(std::max(-80.,threshold-halfKnee));
        const auto kneeRight=px(std::min(0.,threshold+halfKnee));
        g.setColour(t::warning.withAlpha(.08f));
        if(kneeRight>kneeLeft)g.fillRect(juce::Rectangle<float>(kneeLeft,graph.getY(),kneeRight-kneeLeft,graph.getHeight()));
        g.setColour(t::warning.withAlpha(.65f));g.drawVerticalLine(juce::roundToInt(px(threshold)),graph.getY(),graph.getBottom());
        // These are detector-lane maxima, not points on the output curve.
        // Values outside the display range are pinned to its edge; footer
        // retains the actual numerical reading.
        if(detectorValid&&graph.getWidth()>2.f){
            const auto peakX=std::clamp(px(detectorSnapshot.peakDb),graph.getX()+1.f,graph.getRight()-1.f);
            const auto rmsX=std::clamp(px(detectorSnapshot.rmsDb),graph.getX()+1.f,graph.getRight()-1.f);
            g.setColour(detectorPeakColour().withAlpha(.75f));
            g.drawVerticalLine(juce::roundToInt(peakX),graph.getY(),graph.getBottom());
            g.setColour(detectorRmsColour().withAlpha(.85f));
            for(float y=graph.getY();y<graph.getBottom();y+=7.f)
                g.drawLine(rmsX,y,rmsX,std::min(y+3.f,graph.getBottom()),1.5f);
        }
        juce::Path wet,mixed;
        for(int i=0;i<CompressorCurveSamples::count;++i)
        {
            const double in=CompressorCurveSamples::input(i);const auto& point=curveSamples.at(i);
            if(i==0){wet.startNewSubPath(px(in),py(point.wetDb));mixed.startNewSubPath(px(in),py(point.mixedDb));}
            else {wet.lineTo(px(in),py(point.wetDb));mixed.lineTo(px(in),py(point.mixedDb));}
        }
        g.setColour(t::electricBlue);g.strokePath(wet,juce::PathStrokeType(2.f));
        g.setColour(t::cyan);g.strokePath(mixed,juce::PathStrokeType(1.5f));
        const compressorGraph::Geometry geometry{graph.getWidth(),graph.getHeight()};
        if(geometry.valid()){
            g.setFont(juce::Font(juce::FontOptions(9.f).withStyle("Bold")));
            for(auto field:{CurveField::threshold,CurveField::ratio,CurveField::knee}){
                const auto point=geometry.handle(field,curveTarget[0],curveTarget[1],curveTarget[2]);
                const juce::Rectangle<float> marker{graph.getX()+float(point.x)-7.f,graph.getY()+float(point.y)-7.f,14.f,14.f};
                const auto colour=field==CurveField::threshold?t::warning:field==CurveField::ratio?t::electricBlue:t::cyan;
                g.setColour(field==curveDragField?colour:t::background);g.fillEllipse(marker);
                g.setColour(colour);g.drawEllipse(marker,1.3f);
                g.setColour(field==curveDragField?t::background:t::text);
                g.drawText(field==CurveField::threshold?"T":field==CurveField::ratio?"R":"K",marker.toNearestInt(),juce::Justification::centred);
            }
        }
    }
    void drawHistory(juce::Graphics& g)
    {
        namespace t=synthcat::theme;
        g.setColour(t::background);g.fillRoundedRectangle(plotArea.toFloat(),4.f);
        auto a=plotArea.reduced(8);g.setColour(t::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
        g.drawFittedText("HISTORY",a.removeFromTop(21).withTrimmedRight(216),juce::Justification::centredLeft,1);
        const auto& plotted=historyView.display(history);
        const auto span=historyView.spanBins(plotted);
        const auto first=plotted.count>span?plotted.count-span:0u;
        const bool plotLive=historyView.isFrozen() || valid;
        auto legend=a.removeFromBottom(15);
        g.setColour(t::electricBlue);g.drawText("IN",legend.removeFromLeft(28),juce::Justification::centredLeft);
        g.setColour(t::cyan);g.drawText("OUT",legend.removeFromLeft(36),juce::Justification::centredLeft);
        g.setColour(t::warning);g.drawText("GR",legend.removeFromLeft(28),juce::Justification::centredLeft);
        g.setColour(t::textDim);g.drawFittedText(juce::String(historyView.getSeconds())+" s / "+(historyView.isFrozen()?"FROZEN":valid&&plotted.count?"LIVE":"HOLD / NO DATA"),legend,juce::Justification::centredRight,1);
        auto graph=a.withTrimmedLeft(24).withTrimmedRight(22).toFloat();
        if(graph.isEmpty())return;
        for(int i=0;i<=3;++i)
        {
            const float y=graph.getY()+graph.getHeight()*static_cast<float>(i)/3.f;
            g.setColour(t::panelEdge);g.drawHorizontalLine(juce::roundToInt(y),graph.getX(),graph.getRight());
            g.setColour(t::textDim);g.drawText(juce::String(-20*i),juce::roundToInt(graph.getX())-24,juce::roundToInt(y)-5,22,10,juce::Justification::centredRight);
            g.drawText(juce::String(8*i),juce::roundToInt(graph.getRight())+2,juce::roundToInt(y)-5,20,10,juce::Justification::centredLeft);
        }
        juce::Graphics::ScopedSaveState save(g);g.reduceClipRegion(graph.toNearestInt());
        for(int trace=0;trace<3;++trace)
        {
            juce::Path path;
            for(unsigned i=first;i<plotted.count;++i)
            {
                const float f=plotCache.values(plotted,i)[static_cast<unsigned>(trace)];
                const float x=graph.getRight()-graph.getWidth()*static_cast<float>(plotted.count-1-i)/static_cast<float>(span-1);
                const float y=graph.getY()+graph.getHeight()*f;
                if(i==first)path.startNewSubPath(x,y);else path.lineTo(x,y);
            }
            g.setColour((trace==0?t::electricBlue:trace==1?t::cyan:t::warning).withAlpha(plotLive?1.f:.4f));
            g.strokePath(path,juce::PathStrokeType(1.3f));
        }
    }
    void drawSidechainResponse(juce::Graphics& g) {
        namespace t=synthcat::theme;
        auto area=scLabelArea.reduced(2,1);auto label=area.removeFromLeft(33);
        g.setColour(t::textDim);g.drawFittedText("SC EQ",label,juce::Justification::centredLeft,1);
        auto graph=area.toFloat().reduced(1.f);if(graph.isEmpty())return;
        const bool hp=read(params::id::compressorScHpEnabled,0)>=.5,lp=read(params::id::compressorScLpEnabled,0)>=.5;
        sidechainPreview.update(processor.getSampleRate(),hp,lp,read(params::id::compressorScHpHz,80),read(params::id::compressorScLpHz,12000));
        juce::Path path;
        for(int i=0;i<CompressorSidechainPreview::count;++i){
            const auto x=graph.getX()+graph.getWidth()*float(i)/float(CompressorSidechainPreview::count-1);
            const auto y=graph.getY()+graph.getHeight()*sidechainPreview.at(i);
            if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);
        }
        g.setColour(t::background);g.fillRoundedRectangle(graph,2.f);
        g.setColour(hp||lp?t::cyan:t::textDim);g.strokePath(path,juce::PathStrokeType(1.f));
    }
    void drawReduction(juce::Graphics& g)
    {
        namespace t=synthcat::theme;
        g.setColour(t::background);g.fillRoundedRectangle(grArea.toFloat(),4.f);
        auto a=grArea.reduced(6);g.setFont(juce::Font(juce::FontOptions(10.f)));g.setColour(t::textDim);
        g.drawText("IN/OUT dBFS / GR dB",a.removeFromTop(16),juce::Justification::centred);
        g.drawText(valid?"LIVE":lastSequence?"WAIT / HOLD":"NO DATA",a.removeFromBottom(14),juce::Justification::centred);
        const bool available=valid&&history.count>0;
        const auto bin=available?history.bins[history.count-1]:dynamics::CompressorHistory::Bin{};
        for(int group=0;group<3;++group)
        {
            auto col=a.removeFromLeft(a.getWidth()/(3-group)).reduced(2,0);
            g.setColour(t::textDim);g.drawText(group==0?"IN":group==1?"OUT":"GR",col.removeFromTop(13),juce::Justification::centred);
            auto values=col.removeFromBottom(14);
            const auto v=group==0?bin.input:group==1?bin.output:bin.gain;
            float maxDb=group==2?0.f:-240.f;
            for(unsigned c=0;c<2;++c)
            {
                auto track=col.removeFromLeft(col.getWidth()/static_cast<int>(2-c)).reduced(2,0).toFloat();
                const float db=juce::Decibels::gainToDecibels(v[c],-240.f);
                maxDb=std::max(maxDb,group==2?-db:db);
                g.setColour(t::track);g.fillRect(track);
                if(available)
                {
                    const float f=juce::jlimit(0.f,1.f,group==2?-db/24.f:1.f+db/60.f);
                    g.setColour(group==2?t::warning:db>0.f?t::overload:group==0?t::electricBlue:t::cyan);
                    g.fillRect(group==2?track.withHeight(track.getHeight()*f):track.withTop(track.getBottom()-track.getHeight()*f));
                }
                g.setColour(t::text);g.drawText(c==0?"L":"R",track.toNearestInt().withHeight(12),juce::Justification::centred);
            }
            g.setColour(t::text);g.drawFittedText(available?juce::String(maxDb,1):"--",values,juce::Justification::centred,1);
        }
    }
    SynthCatProcessor& processor;
    dynamics::CompressorHistory::Snapshot history;
    CompressorHistoryView historyView;
    CompressorPlotCache plotCache;
    juce::TextButton historyButton{"HISTORY"}, freezeButton{"FREEZE"};
    juce::ComboBox presetSelector,timeScale;
    int lastReflectedPreset=0;
    std::array<double,5> curveTarget{1.,0.,-1.,0.,0.};
    dynamics::CompressorStyle curveStyle=dynamics::CompressorStyle::Digital;
    bool showHistory=false;
    HostToggleButton bypass{"BYPASS"},autoReleaseButton{"AUTO"};HostComboBox detector,sourceSelector,styleSelector;
    std::unique_ptr<State::ButtonAttachment> autoReleaseAttachment;
    HostSlider lookaheadControl;
    std::unique_ptr<State::SliderAttachment> lookaheadAttachment;
    juce::Rectangle<int> lookaheadLabelArea,lookaheadStatusArea;
    std::array<HostToggleButton,2> scEnable;
    std::array<HostSlider,2> scFrequency;
    std::array<std::unique_ptr<State::ButtonAttachment>,2> scEnableAttachment;
    std::array<std::unique_ptr<State::SliderAttachment>,2> scFrequencyAttachment;
    juce::Rectangle<int> scLabelArea;
    std::array<HostSlider,8> knobs;std::array<juce::Label,8> labels;
    std::array<juce::Rectangle<int>,8> controlTiles;
    std::unique_ptr<State::ButtonAttachment> bypassAttachment;
    std::unique_ptr<State::ComboBoxAttachment> detectorAttachment,sourceAttachment,styleAttachment;
    std::array<std::unique_ptr<State::SliderAttachment>,8> attachments;
    CompressorTransferModel transfer;
    CompressorCurveSamples curveSamples;
    CompressorSidechainPreview sidechainPreview;
    juce::RangedAudioParameter* curveParameter=nullptr;
    CurveField curveDragField=CurveField::none;
    compressorGraph::Geometry curveDragGeometry;
    juce::Point<float> curveMouseStart;
    float curveExpected=0.f;
    double curveStart=0.;
    dynamics::CompressorTelemetry::Snapshot snapshot;
    dynamics::CompressorDetectorTelemetry::Snapshot detectorSnapshot;
    bool detectorValid=false;
    std::uint32_t lastSequence=0;double lastUpdate=0.;bool valid=false,sawAdvance=false;
    juce::Rectangle<int> titleArea,statusArea,noteArea,plotArea,grArea;
};
}
