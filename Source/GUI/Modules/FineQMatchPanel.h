#pragma once
#include "../../PluginProcessor.h"
#include "FineQMatchSession.h"
#include "../Components/HostParameterControl.h"
#include "GUI/Theme/Colours.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>
#include <memory>

namespace synthcat::gui {
// Dedicated message-thread view. The processor owns capture; the fit worker
// owns computation. Never write parameters while previewing or measuring.
class FineQMatchPanel final : public juce::Component, private juce::Timer {
    using Bridge=SynthCatProcessor::MatchCapture;
    using Status=Bridge::Status;
    using Gain=eq::EQAutoGain;
public:
    explicit FineQMatchPanel(SynthCatProcessor& p):processor(p) {
        setComponentID("eq_match_panel");setTitle("FineQ EQ Match and Auto Gain");
        setInterceptsMouseClicks(true,true);setWantsKeyboardFocus(true);
        title.setText("EQ MATCH  /  AUTO GAIN",juce::dontSendNotification);
        title.setFont(juce::Font(juce::FontOptions(15.f).withStyle("Bold")));
        for(auto* label:{&sourceStatus,&referenceStatus,&message,&gainStatus}){
            label->setFont(juce::Font(juce::FontOptions(11.f)));
            label->setColour(juce::Label::textColourId,theme::textDim);
        }
        sourceStatus.setComponentID("eq_match_source_status");
        referenceStatus.setComponentID("eq_match_reference_status");
        message.setComponentID("eq_match_status");gainStatus.setComponentID("eq_match_gain_status");
        source.setComponentID("eq_match_capture_source");source.setTitle("Capture programme from MAR main input");
        reference.setComponentID("eq_match_capture_reference");reference.setTitle("Capture reference from selected input");
        referenceInput.setComponentID("eq_match_reference_input");referenceInput.setTitle("Reference input");
        referenceInput.addItemList({"Main input","External sidechain"},1);
        referenceInput.setSelectedId(2,juce::dontSendNotification);
        duration.setComponentID("eq_match_duration");duration.setTitle("Capture duration");
        for(int s:{1,3,5,10,20,30,60})duration.addItem(juce::String(s)+" s",s);
        duration.setSelectedId(10,juce::dontSendNotification);
        strength.setComponentID("eq_match_strength");strength.setTitle("Correction strength");
        strength.setSliderStyle(juce::Slider::LinearHorizontal);
        strength.setTextBoxStyle(juce::Slider::TextBoxRight,false,60,20);
        strength.setRange(0,100,1);strength.setValue(100,juce::dontSendNotification);strength.setTextValueSuffix(" %");
        bands.setComponentID("eq_match_band_limit");bands.setTitle("Maximum generated bands");
        for(int i=1;i<=8;++i)bands.addItem(juce::String(i)+" bands",i);
        bands.setSelectedId(8,juce::dontSendNotification);
        calculate.setComponentID("eq_match_calculate");calculate.setTitle("Calculate correction without changing audio");
        apply.setComponentID("eq_match_apply");apply.setTitle("Add proposed bands as one EQ edit");
        apply.setColour(juce::TextButton::buttonColourId,theme::cyan.darker(.75f));
        cancel.setComponentID("eq_match_cancel");cancel.setTitle("Cancel capture or calculation");
        measure.setComponentID("eq_match_measure_gain");measure.setTitle("Play programme first, then measure aligned input/output RMS compensation");
        applyGain.setComponentID("eq_match_apply_gain");applyGain.setTitle("Apply measured compensation as an automatable EQ parameter");
        resetGain.setComponentID("eq_match_reset_gain");resetGain.setTitle("Reset EQ gain compensation to zero");
        addAndMakeVisible(applyGain);addAndMakeVisible(resetGain);
        appliedGain.setComponentID(eq::hostAutoGainId);appliedGain.setTitle("Applied EQ Auto Gain");
        appliedGain.setTooltip("Applied EQ gain; right-click for host automation");
        appliedGain.setSliderStyle(juce::Slider::LinearHorizontal);
        appliedGain.setTextBoxStyle(juce::Slider::TextBoxRight,false,68,20);
        appliedGain.setRange(-12.,12.,.01);appliedGain.setTextValueSuffix(" dB");
        appliedGain.setDoubleClickReturnValue(true,0.);
        addAndMakeVisible(appliedGain);
        gainAttachment=std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts,eq::hostAutoGainId,appliedGain);
        close.setComponentID("eq_match_close");close.setTitle("Close EQ Match");
        for(auto* c:std::array<juce::Component*,15>{&title,&source,&reference,&sourceStatus,&referenceStatus,&referenceInput,
            &duration,&strength,&bands,&calculate,&apply,&cancel,&measure,&gainStatus,&message})addAndMakeVisible(c);
        addAndMakeVisible(close);
        source.onClick=[this]{startCapture(Bridge::Slot::source,Bridge::Input::main);};
        reference.onClick=[this]{startCapture(Bridge::Slot::reference,referenceInput.getSelectedId()==2?Bridge::Input::auxiliary:Bridge::Input::main);};
        strength.onValueChange=[this]{discardFit();setMessage("Strength changed. Calculate again.");syncButtons();};
        bands.onChange=[this]{discardFit();setMessage("Band limit changed. Calculate again.");syncButtons();};
        calculate.onClick=[this]{beginFit();};
        apply.onClick=[this]{applyFit();};
        cancel.onClick=[this]{cancelTasks();setMessage("Cancelled.");syncButtons();};
        measure.onClick=[this]{startMeasurement();};
        applyGain.onClick=[this]{const bool ok=processor.applyMeasuredEQAutoGain(measuredToken);measuredToken=0;setMessage(ok?"Gain applied. Global Undo available.":"Measurement expired. Measure again.");syncButtons();};
        resetGain.onClick=[this]{if(processor.setEQAutoGainDb(0.f))setMessage("EQ gain reset.");syncButtons();};
        close.onClick=[this]{if(onClose)onClose();};
        setMessage("Capture source and reference, then calculate a preview.");
        syncButtons();
    }
    ~FineQMatchPanel() override {shutdown();}
    std::function<void()> onClose;
    std::function<void(const fineq::Selection&)> onApplied;
    void setOpen(bool open) {
        if(open==isVisible())return;
        if(open){setVisible(true);if(isShowing())grabKeyboardFocus();poll();startTimerHz(10);}
        else {shutdown();setVisible(false);}
    }
    void shutdown() {
        stopTimer();cancelTasks();gainToken=0;
    }
    void resized() override {
        auto area=getLocalBounds().reduced(10);
        auto header=area.removeFromTop(25);close.setBounds(header.removeFromRight(58).reduced(2,1));title.setBounds(header);
        auto row=area.removeFromTop(27);
        source.setBounds(row.removeFromLeft(std::min(124,row.getWidth()/3)).reduced(2,2));
        duration.setBounds(row.removeFromRight(std::min(86,row.getWidth()/3)).reduced(2,2));sourceStatus.setBounds(row);
        row=area.removeFromTop(27);
        reference.setBounds(row.removeFromLeft(std::min(124,row.getWidth()/3)).reduced(2,2));
        referenceInput.setBounds(row.removeFromRight(std::min(160,row.getWidth()/2)).reduced(2,2));referenceStatus.setBounds(row);
        row=area.removeFromTop(27);
        bands.setBounds(row.removeFromRight(std::min(106,row.getWidth()/3)).reduced(2,2));strength.setBounds(row.withTrimmedLeft(70).reduced(2,2));
        row=area.removeFromTop(29);const int cell=row.getWidth()/3;
        calculate.setBounds(row.removeFromLeft(cell).reduced(2,2));apply.setBounds(row.removeFromLeft(cell).reduced(2,2));cancel.setBounds(row.reduced(2,2));
        row=area.removeFromBottom(28);
        measure.setBounds(row.removeFromLeft(std::min(140,row.getWidth()/3)).reduced(2,2));
        resetGain.setBounds(row.removeFromRight(std::min(70,row.getWidth()/4)).reduced(2,2));
        applyGain.setBounds(row.removeFromRight(std::min(96,row.getWidth()/3)).reduced(2,2));gainStatus.setBounds(row);
        row=area.removeFromBottom(25);
        appliedGain.setBounds(row.removeFromRight(std::min(175,row.getWidth()/3)).reduced(2,2));
        message.setBounds(row);
        plots=area.reduced(2,2);
        repaint();
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(theme::panel);
        g.setColour(theme::panelEdge);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),7.f,1.f);
        g.setColour(theme::textDim);g.setFont(juce::Font(juce::FontOptions(11.f)));
        g.drawText("Strength",10,79,70,27,juce::Justification::centredLeft);
        if(plots.getHeight()<32||plots.getWidth()<20)return;
        auto area=plots;const bool horizontal=area.getWidth()>=440;
        const bool split=horizontal||area.getHeight()>=105;
        auto profile=horizontal?area.removeFromLeft(area.getWidth()/2).withTrimmedRight(3):split?area.removeFromTop(area.getHeight()/2):area;
        drawGrid(g,profile,"Cell power, peak-relative dB | Source cyan / Ref orange");
        if(snapshot.takes[0].status==Status::complete)drawPower(g,profile,snapshot.takes[0].power,theme::cyan);
        if(snapshot.takes[1].status==Status::complete)drawPower(g,profile,snapshot.takes[1].power,theme::warning);
        if(split){
            auto response=horizontal?area.withTrimmedLeft(3):area.withTrimmedTop(4);drawGrid(g,response,"Proposed additive correction | +/-18 dB");
            if(proposal){
                auto inner=response.reduced(4).withTrimmedTop(13);
                drawCurve(g,inner,proposal->fit.response,theme::cyan,-18.,18.);
            }
        }
    }
private:
    void timerCallback() override {if(isShowing())poll();else shutdown();}
    static juce::String takeText(const Bridge::Take& t) {
        switch(t.status){
            case Status::idle:return "Not captured";
            case Status::waiting:return "Waiting for playback";
            case Status::capturing:return "Capturing "+juce::String(t.seconds,1)+" s";
            case Status::complete:return "Ready | "+juce::String(t.seconds,1)+" s";
            default:return "Invalid / cancelled";
        }
    }
    bool samePair()const noexcept {
        return appliedSource!=0&&appliedReference!=0&&snapshot.takes[0].token==appliedSource&&snapshot.takes[1].token==appliedReference;
    }
    void setMessage(const juce::String& s){message.setText(s,juce::dontSendNotification);message.setTooltip(s);}
    void discardFit(){if(worker)worker->cancel();ticket=0;pending.reset();proposal.reset();repaint();}
    void cancelTasks(){
        discardFit();
        if(captureToken&&processor.matchCaptureCommand()==captureToken)processor.cancelMatchCapture();
        captureToken=0;
        if(gainToken&&processor.eqAutoGainCommand()==gainToken)processor.cancelEQAutoGain();
        gainToken=0;measuredToken=0;gainStatus.setText("No current measurement",juce::dontSendNotification);
    }
    void startCapture(Bridge::Slot slot,Bridge::Input input){
        discardFit();
        if(gainToken){if(processor.eqAutoGainCommand()==gainToken)processor.cancelEQAutoGain();gainToken=0;}
        const auto token=processor.requestMatchCapture(slot,input,unsigned(duration.getSelectedId()));
        if(!token){setMessage("Capture unavailable. Prepare FineQ and try again.");return;}
        captureToken=token;captureSlot=unsigned(slot);
        setMessage("Capture armed. Play the requested material.");
        syncButtons();
    }
    void beginFit(){
        discardFit();
        if(samePair()){setMessage("Already applied. Capture a new pair before matching again.");return;}
        fineq::MatchRequest r;
        const auto result=processor.prepareMatchRequest(strength.getValue()/100.,std::size_t(bands.getSelectedId()),r);
        if(result.failed()){setMessage(result.getErrorMessage());syncButtons();return;}
        try{
            if(!worker)worker=std::make_unique<fineq::MatchWorker>();
            pending=r;fitRevision=processor.eqAcceptedRevision();ticket=worker->submit(r);
        }catch(...){discardFit();setMessage("Cannot start match calculation.");syncButtons();return;}
        setMessage("Calculating correction...");syncButtons();
    }
    bool current(const fineq::MatchRequest& r)const noexcept{
        return processor.eqStreamActive()&&processor.getSampleRate()==r.source.rate&&
            unsigned(processor.getMainBusNumInputChannels())==r.channels&&fitRevision==processor.eqAcceptedRevision()&&
            fineq::matchCaptureCurrent(r,snapshot,processor.matchCaptureCommand());
    }
    void applyFit(){
        if(!proposal||!current(proposal->request)){discardFit();setMessage("Preview changed. Calculate again.");syncButtons();return;}
        const auto selected=proposal->added;
        const auto result=processor.applyMatchProposal(*proposal);
        if(result.wasOk()){
            appliedSource=proposal->request.sourceToken;appliedReference=proposal->request.referenceToken;
            discardFit();setMessage("Bands requested. Close Match to edit nodes or use global Undo.");
            if(onApplied)onApplied(selected);
        }else {discardFit();setMessage(result.getErrorMessage());}
        syncButtons();
    }
    void startMeasurement(){
        if(gainToken){if(processor.eqAutoGainCommand()==gainToken)processor.cancelEQAutoGain();gainToken=0;}
        const auto t=processor.requestEQAutoGain();
        if(!t){gainStatus.setText("Measurement unavailable",juce::dontSendNotification);return;}
        measuredToken=0;gainToken=t;gainStatus.setText("Measuring 3 seconds of aligned RMS...",juce::dontSendNotification);syncButtons();
    }
    void syncButtons(){
        const bool active=processor.eqStreamActive();
        const bool busy=captureToken!=0;
        source.setEnabled(active&&!busy&&!gainToken);reference.setEnabled(active&&!busy&&!gainToken);
        calculate.setEnabled(active&&!busy&&!gainToken&&!ticket&&!samePair()&&snapshot.takes[0].status==Status::complete&&snapshot.takes[1].status==Status::complete);
        apply.setEnabled(active&&!busy&&!gainToken&&proposal&&proposal->added.any());
        cancel.setEnabled(busy||ticket||proposal.has_value()||gainToken);
        measure.setEnabled(active&&!busy&&!ticket&&!gainToken);
        applyGain.setEnabled(active&&!busy&&!ticket&&!gainToken&&measuredToken!=0);
        resetGain.setEnabled(!gainToken&&processor.getEQAutoGainDb()!=0.f);
    }
    void poll(){
        const bool fresh=processor.readMatchCapture(snapshot);
        const auto command=processor.matchCaptureCommand();
        if(captureToken){
            const auto& t=snapshot.takes[captureSlot];
            if(command!=captureToken){captureToken=0;setMessage("Capture superseded.");}
            else if(t.token==captureToken&&(t.status==Status::complete||t.status==Status::invalid)){
                captureToken=0;setMessage(t.status==Status::complete?"Capture ready. Capture the other input or calculate.":"Capture invalid. Check playback and input routing.");
            }
        }
        sourceStatus.setText(takeText(snapshot.takes[0]),juce::dontSendNotification);
        referenceStatus.setText(takeText(snapshot.takes[1]),juce::dontSendNotification);
        if((pending&&!current(*pending))||(proposal&&!current(proposal->request))){
            discardFit();setMessage("Capture or EQ changed. Calculate again.");
        }
        if(ticket&&worker){
            fineq::MatchWorker::Completion c;
            if(worker->read(c)&&c.ticket==ticket){
                ticket=0;pending.reset();
                if(c.proposal.result!=fineq::Result::ok){setMessage("No valid fit. Use broadband, non-silent captures.");}
                else if(!current(c.proposal.request)){setMessage("Preview stale. Calculate again.");}
                else{
                    proposal=std::move(c.proposal);
                    const auto& f=proposal->fit;
                    if(!f.count)setMessage(proposal->request.budget==0?"No free bands. Existing bands preserved.":"No bands needed at this strength.");
                    else setMessage(juce::String(int(f.count))+" bands | Shape RMS "+juce::String(f.initialRms,2)+" -> "+juce::String(f.rms,2)+" dB | Predicted gain "+(proposal->predictedGain.valid?juce::String(proposal->predictedGain.db,1)+" dB":"n/a"));
                    repaint();
                }
            }
        }
        if(gainToken){
            Gain::Result r;
            if(processor.readEQAutoGain(r)&&r.token==gainToken){
                if(r.status==Gain::Status::complete||r.status==Gain::Status::invalid||r.status==Gain::Status::idle){
                    measuredToken=r.status==Gain::Status::complete?r.token:0;gainToken=0;
                    if(r.status!=Gain::Status::complete)setMessage("Measurement invalid. Play programme with active EQ and no seeks.");
                    gainStatus.setText(r.status==Gain::Status::complete?
                        "Suggested "+juce::String(r.db,2)+" dB RMS"+(r.limited?" (limited)":"")+" | Not applied":
                        "Measurement invalid. Play programme with active EQ and no seeks.",juce::dontSendNotification);
                }else gainStatus.setText("Measuring "+juce::String(r.seconds,1)+" / 3 s",juce::dontSendNotification);
            }else if(!processor.eqStreamActive()||processor.eqAutoGainCommand()!=gainToken){gainToken=0;setMessage("Measurement stopped or superseded.");}
        }
        if(measuredToken){
            Gain::Result r;
            if(!processor.readEQAutoGain(r)||r.token!=measuredToken||r.status!=Gain::Status::complete){
                measuredToken=0;setMessage("Measurement no longer current. Measure again.");
            }
        }
        if(!gainToken&&!measuredToken)gainStatus.setText("Applied "+juce::String(processor.getEQAutoGainDb(),2)+" dB",juce::dontSendNotification);
        syncButtons();if(fresh)repaint();
    }
    static void drawGrid(juce::Graphics& g,juce::Rectangle<int> r,const juce::String& text){
        g.setColour(theme::background);g.fillRoundedRectangle(r.toFloat(),4.f);
        g.setColour(theme::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
        g.drawFittedText(text,r.withHeight(14).reduced(4,0),juce::Justification::centredLeft,1);
        auto p=r.reduced(4).withTrimmedTop(13);
        g.setColour(theme::panelEdge);
        for(int i=1;i<4;++i){const float y=p.getY()+p.getHeight()*i/4.f;g.drawHorizontalLine(int(y),float(p.getX()),float(p.getRight()));}
        for(int i=1;i<8;++i){const float x=p.getX()+p.getWidth()*i/8.f;g.drawVerticalLine(int(x),float(p.getY()),float(p.getBottom()));}
    }
    static void drawCurve(juce::Graphics& g,juce::Rectangle<int> r,const fineq::MatchProfile::Curve& c,juce::Colour colour,double lo,double hi){
        if(r.isEmpty())return;
        juce::Path path;
        for(std::size_t i=0;i<c.size();++i){
            const float x=r.getX()+r.getWidth()*float(i)/float(c.size()-1);
            const float y=r.getBottom()-r.getHeight()*float((std::clamp(c[i],lo,hi)-lo)/(hi-lo));
            if(i==0)path.startNewSubPath(x,y);else path.lineTo(x,y);
        }
        g.setColour(colour);g.strokePath(path,juce::PathStrokeType(1.5f));
    }
    static void drawPower(juce::Graphics& g,juce::Rectangle<int> r,const Bridge::Core::Curve& p,juce::Colour colour){
        const double peak=*std::max_element(p.begin(),p.end());if(!(peak>0.))return;
        fineq::MatchProfile::Curve db{};
        for(std::size_t i=0;i<p.size();++i)db[i]=10.*std::log10(std::max(1.e-6,p[i]/peak));
        drawCurve(g,r.reduced(4).withTrimmedTop(13),db,colour,-60.,0.);
    }
    SynthCatProcessor& processor;
    juce::Label title,sourceStatus,referenceStatus,message,gainStatus;
    juce::TextButton source{"Capture source"},reference{"Capture reference"},calculate{"Calculate"},apply{"Apply bands"},cancel{"Cancel"},measure{"Measure Auto Gain"},close{"Close"},applyGain{"Apply gain"},resetGain{"Reset"};
    juce::ComboBox referenceInput,duration,bands;juce::Slider strength;
    HostSlider appliedGain;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> gainAttachment;
    juce::Rectangle<int> plots;
    Bridge::Snapshot snapshot{};
    std::unique_ptr<fineq::MatchWorker> worker;
    std::optional<fineq::MatchRequest> pending;
    std::optional<fineq::MatchProposal> proposal;
    std::uint64_t ticket=0,captureToken=0,gainToken=0,measuredToken=0,appliedSource=0,appliedReference=0;
    unsigned captureSlot=0,fitRevision=0;
};
}
