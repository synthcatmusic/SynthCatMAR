#pragma once
#include "../Components/HostParameterControl.h"
#include "PluginProcessor.h"
#include "GUI/Theme/Colours.h"
#include "ThreeBandDetectorRowLayout.h"
#include <array>
#include <memory>
#include <cmath>

namespace synthcat::gui {
// Message thread only. Source choices are attached to the Phase 8 APVTS parameters.
class ThreeBandPanel final : public juce::Component, private juce::Timer {
    using State=juce::AudioProcessorValueTreeState;
    struct Control final : juce::Component {
        juce::Label label; HostSlider slider;
        std::unique_ptr<State::SliderAttachment> attachment;
        Control(State& s,const char* id,const char* name){
            label.setText(name,juce::dontSendNotification);label.setFont(juce::Font(juce::FontOptions(11.f)));
            slider.setComponentID(id);slider.setName(name);slider.setSliderStyle(juce::Slider::LinearHorizontal);
            slider.setTextBoxStyle(juce::Slider::TextBoxRight,false,72,20);
            if(auto* p=s.getParameter(id)){slider.setTooltip(p->getName(80)+" / "+p->getLabel());slider.setDoubleClickReturnValue(true,p->convertFrom0to1(p->getDefaultValue()));}
            addAndMakeVisible(label);addAndMakeVisible(slider);attachment=std::make_unique<State::SliderAttachment>(s,id,slider);
        }
        void resized() override {auto a=getLocalBounds();label.setBounds(a.removeFromLeft(std::min(76,a.getWidth()/3)));slider.setBounds(a);}
    };
    struct Page final : juce::Component {
        std::array<std::unique_ptr<Control>,8> controls;
        HostComboBox detector,source;HostToggleButton solo{"SOLO"},mute{"MUTE"};
        std::unique_ptr<State::ComboBoxAttachment> detectorAttachment,sourceAttachment;
        std::unique_ptr<State::ButtonAttachment> soloAttachment,muteAttachment;
        Page(State& s,unsigned k){
            const auto& ids=params::id::multibandBand[k];
            constexpr const char* labels[]{"Thresh. dB","Ratio :1","Knee dB","Attack ms","Release ms","Makeup dB","Mix %","Link %"};
            for(unsigned i=0;i<8;++i){controls[i]=std::make_unique<Control>(s,ids[i],labels[i]);addAndMakeVisible(*controls[i]);}
            detector.addItem("Peak",1);detector.addItem("RMS",2);detector.setComponentID(ids[8]);detector.setTooltip("Detector: Peak or RMS");
            const auto* sourceId=params::id::multibandDetectorSource[k];
            source.setComponentID(sourceId);
            source.setName("Detector source");
            source.addItem("Internal",1);source.addItem("Pre",2);source.addItem("External",3);
            source.setTooltip("Requested detector source for this band: Internal = local band; Pre = SMT input before gain; External = auxiliary input. Unavailable history falls back to Internal; an enabled silent bus is valid silence. Selection does not confirm a host connection.");
            detector.setName("Detector mode");
            solo.setComponentID(ids[9]);mute.setComponentID(ids[10]);solo.setTooltip("Solo changes exported audio");mute.setTooltip("Mute changes exported audio");
            addAndMakeVisible(detector);addAndMakeVisible(source);addAndMakeVisible(solo);addAndMakeVisible(mute);
            detectorAttachment=std::make_unique<State::ComboBoxAttachment>(s,ids[8],detector);
            sourceAttachment=std::make_unique<State::ComboBoxAttachment>(s,sourceId,source);
            soloAttachment=std::make_unique<State::ButtonAttachment>(s,ids[9],solo);muteAttachment=std::make_unique<State::ButtonAttachment>(s,ids[10],mute);
        }
        void resized() override {auto a=getLocalBounds();auto bottom=a.removeFromBottom(25);
            const auto widths=ThreeBandDetectorRowLayout::widths(bottom.getWidth());
            detector.setBounds(bottom.removeFromLeft(widths[0]).reduced(2));
            source.setBounds(bottom.removeFromLeft(widths[1]).reduced(2));
            solo.setBounds(bottom.removeFromLeft(widths[2]));mute.setBounds(bottom.removeFromLeft(widths[3]));
            for(unsigned row=0;row<4;++row){auto r=a.removeFromTop(a.getHeight()/static_cast<int>(4-row));controls[row*2]->setBounds(r.removeFromLeft(r.getWidth()/2).reduced(2,1));controls[row*2+1]->setBounds(r.reduced(2,1));}}
    };
public:
    explicit ThreeBandPanel(SynthCatProcessor& p):processor(p),adjustable(p.apvts.getParameter(params::id::multibandLowCut)!=nullptr),bypassAttachment(p.apvts,params::id::multibandBypass,bypass){
        namespace id=params::id;setComponentID("multiband_panel");bypass.setComponentID(id::multibandBypass);bypass.setTooltip("Local bypass; internal meters remain active");addAndMakeVisible(bypass);
        mix=std::make_unique<Control>(p.apvts,id::multibandMix,"Global mix %");addAndMakeVisible(*mix);
        if(adjustable){low=std::make_unique<Control>(p.apvts,id::multibandLowCut,"Low cut Hz");high=std::make_unique<Control>(p.apvts,id::multibandHighCut,"High cut Hz");addAndMakeVisible(*low);addAndMakeVisible(*high);}
        if(p.apvts.getParameter(id::multibandPhase)){
            phaseChoice.addItem("Minimum Phase",1);phaseChoice.addItem("Linear Phase",2);
            phaseChoice.setComponentID(id::multibandPhase);
            phaseChoice.setTooltip("In Live Switch mode changes start next audio block (5 ms crossfade; transient cancellations possible). Minimum Latency mode applies on host preparation.");
            addAndMakeVisible(phaseChoice);phaseStatus.setComponentID("multiband_phase_status");
            phaseStatus.setFont(juce::Font(juce::FontOptions(10.f)));phaseStatus.setTooltip(phaseChoice.getTooltip());addAndMakeVisible(phaseStatus);
            phaseAttachment=std::make_unique<State::ComboBoxAttachment>(p.apvts,id::multibandPhase,phaseChoice);
            if(p.apvts.getParameter(id::multibandLatencyPolicy)){
                policyChoice.addItem("Min Latency",1);policyChoice.addItem("Live (exp.)",2);
                policyChoice.setComponentID(id::multibandLatencyPolicy);
                policyChoice.setTooltip("Policy applies on next host preparation; Live uses constant FIR latency and both engines. Meters follow the requested engine without clearing the history; a 10 ms bin can span a phase request.");
                addAndMakeVisible(policyChoice);policyAttachment=std::make_unique<State::ComboBoxAttachment>(p.apvts,id::multibandLatencyPolicy,policyChoice);
            }
        }
        historyExpand.setComponentID("multiband_history_expand");historyExpand.setButtonText("EXPAND");historyExpand.setTooltip("Expand history without changing audio");historyExpand.onClick=[this]{setHistoryExpanded(!historyExpanded);};addAndMakeVisible(historyExpand);
        for(unsigned k=0;k<3;++k){tabs[k].setButtonText(names[k]);tabs[k].setComponentID(juce::String("multiband_select_")+names[k]);tabs[k].setColour(juce::TextButton::buttonOnColourId,colours[k].darker(.6f));tabs[k].onClick=[this,k]{selectBand(k);};addAndMakeVisible(tabs[k]);pages[k]=std::make_unique<Page>(p.apvts,k);addChildComponent(*pages[k]);}selectBand(0);
    }
    ~ThreeBandPanel() override {stopTimer();}
    void selectBand(unsigned k){if(k>=3)return;selected=k;for(unsigned i=0;i<3;++i){tabs[i].setToggleState(i==k,juce::dontSendNotification);pages[i]->setVisible(i==k&&!historyExpanded);}repaint(cross);repaint(graph);}
    unsigned selectedBand()const noexcept{return selected;}
    bool isHistoryExpanded()const noexcept{return historyExpanded;}
    juce::Rectangle<int> historyBounds()const noexcept{return graph;}
    juce::Rectangle<int> statusBounds()const noexcept{return status;}
    juce::Rectangle<int> bandControlsBounds()const noexcept{return controlsArea;}
    juce::Rectangle<float> historyPlotBounds()const{return graphPlot();}
    void setHistoryExpanded(bool expanded){if(historyExpanded==expanded)return;historyExpanded=expanded;historyExpand.setButtonText(expanded?"COLLAPSE":"EXPAND");for(unsigned k=0;k<3;++k)pages[k]->setVisible(k==selected&&!expanded);resized();repaint();}
    bool hasLiveData()const noexcept{return live;}
    unsigned historyCount()const noexcept{return live?history.count:0u;}
    // Diagnostics are message-thread only, like the rest of the panel.
    std::uint64_t pathBuildCount() const noexcept {return pathBuilds;}
    void visibilityChanged() override {if(isVisible()){refreshNow();startTimerHz(30);}else{stopTimer();invalidateHistory();presentationValid=false;}}
    void refreshNow(){if(!isVisible())return;refreshPresentation();dynamics::ThreeBandHistory::Latest latest;const double now=juce::Time::getMillisecondCounterHiRes();const bool wasLive=live;bool changed=false;
        if(!processor.readMultibandTelemetry(latest)){invalidateHistory();}
        else if(!seen||latest.end!=lastEnd){if(processor.readMultibandHistory(history,true)){lastEnd=history.end;lastUpdate=now;seen=true;live=true;updateGraph();changed=true;}else{invalidateHistory();}}
        else if(now-lastUpdate>500.)live=false;
        if(changed||live!=wasLive){repaint(meters);repaint(graph);}}
    void resized() override {
        const bool compactLayout=getHeight()<420;
        auto a=getLocalBounds().reduced(compactLayout?8:10);auto h=a.removeFromTop(compactLayout?22:24);bypass.setBounds(h.removeFromRight(86));title=h;
        auto r=a.removeFromTop(compactLayout?22:24);
        if(phaseAttachment){phaseChoice.setBounds(r.removeFromLeft(145).reduced(1));if(policyAttachment)policyChoice.setBounds(r.removeFromLeft(110).reduced(1));mix->setBounds(r.reduced(2,0));
            r=a.removeFromTop(compactLayout?16:18);phaseStatus.setBounds(r.removeFromLeft(r.getWidth()*3/5));status=r;
        }else{mix->setBounds(r.removeFromLeft(r.getWidth()/2));status=r;}
        if(adjustable){r=a.removeFromTop(compactLayout?22:24);low->setBounds(r.removeFromLeft(r.getWidth()/2));high->setBounds(r);}
        cross=a.removeFromTop(compactLayout?22:24).reduced(0,1);r=a.removeFromTop(compactLayout?21:23);for(unsigned i=0;i<3;++i)tabs[i].setBounds(r.removeFromLeft(r.getWidth()/static_cast<int>(3-i)).reduced(2,1));
        const int controlsHeight=historyExpanded?0:juce::jlimit(113,169,a.getHeight()/3);
        controlsArea=a.removeFromTop(controlsHeight);for(auto& page:pages)page->setBounds(controlsArea);
        meters=a.removeFromTop(compactLayout?44:58).reduced(0,2);graph=a.reduced(0,2);
        historyExpand.setBounds(graph.reduced(5,2).removeFromTop(18).removeFromRight(80));pathsDirty=true;
    }
    void paint(juce::Graphics& g) override;
private:
    struct Presentation {
        bool globalBypass=false, localBypass=true, audition=false, adjustableActive=false, switching=false, unavailable=false;
        float lowCut=180.f, highCut=2500.f;
    };
    void refreshPresentation(){
        namespace id=params::id;
        Presentation next;
        next.globalBypass=read(id::globalBypass)>=.5f;
        next.localBypass=read(id::multibandBypass)>=.5f;
        for(const auto& ids:id::multibandBand)next.audition=next.audition||read(ids[id::solo])>=.5f||read(ids[id::mute])>=.5f;
        const int active=processor.activeMultibandPhase();
        const int requested=read(id::multibandPhase)>=.5f?1:0;
        next.switching=active==2;
        next.unavailable=active==-2;
        next.adjustableActive=!next.unavailable&&adjustable&&(!phaseAttachment||(active<0||next.switching?requested:active)==0);
        if(phaseAttachment){
            const auto* activeName=active==0?"IIR":active==1?"FIR":active==2?"switching":active==-2?"unavailable":"not prepared";
            const int pol=processor.activeMultibandLatencyPolicy();
            const int polRequest=read(id::multibandLatencyPolicy)>=.5f?1:0;
            const auto label=juce::String("Active: ")+activeName+(active==-2?" / pass-through":active<0?" / on prepare":pol==1?" / live":active!=requested?" / pending reprepare":"")+(pol>=0&&pol!=polRequest?" / policy pending":"");
            if(phaseStatus.getText()!=label)phaseStatus.setText(label,juce::dontSendNotification);
        }
        if(low&&low->isEnabled()!=next.adjustableActive){low->setEnabled(next.adjustableActive);high->setEnabled(next.adjustableActive);}
        if(next.adjustableActive){next.lowCut=read(id::multibandLowCut,180.f);next.highCut=read(id::multibandHighCut,2500.f);}
        const bool statusChanged=!presentationValid||next.globalBypass!=presentation.globalBypass||next.localBypass!=presentation.localBypass||next.unavailable!=presentation.unavailable;
        const bool crossChanged=!presentationValid||next.audition!=presentation.audition||next.adjustableActive!=presentation.adjustableActive||next.switching!=presentation.switching||next.unavailable!=presentation.unavailable||next.lowCut!=presentation.lowCut||next.highCut!=presentation.highCut;
        const bool availabilityChanged=!presentationValid||next.unavailable!=presentation.unavailable;
        presentation=next;presentationValid=true;
        if(availabilityChanged)repaint(graph);
        if(statusChanged)repaint(status);
        if(crossChanged)repaint(cross);
    }
    void invalidateHistory(){live=false;seen=false;history.count=0;cachedCount=0;pathsDirty=true;}
    juce::Rectangle<float> graphPlot() const {auto a=graph.reduced(5,3);a.removeFromTop(20);a.removeFromBottom(13);return a.withTrimmedLeft(23).reduced(5,3).toFloat();}
    void updateGraph(){
        const auto begin=history.end-history.count;unsigned reused=0;
        if(cachedCount&&cachedEnd<=history.end&&begin>=cachedEnd-cachedCount&&begin<cachedEnd){
            const auto offset=static_cast<unsigned>(begin-(cachedEnd-cachedCount));reused=static_cast<unsigned>(cachedEnd-begin);
            if(offset)std::move(historyDb.begin()+offset,historyDb.begin()+offset+reused,historyDb.begin());
        }
        for(unsigned i=reused;i<history.count;++i)for(unsigned k=0;k<3;++k)historyDb[i][k]=std::clamp(-db(history.bins[i][k].minGain)/24.f,0.f,1.f);
        cachedEnd=history.end;cachedCount=history.count;pathsDirty=true;
    }
    void ensurePaths(){if(!pathsDirty)return;pathsDirty=false;++pathBuilds;const auto plot=graphPlot();for(unsigned k=0;k<3;++k){auto& path=paths[k];path.clear();if(plot.isEmpty())continue;path.preallocateSpace(static_cast<int>(cachedCount*3+8));
        for(unsigned i=0;i<cachedCount;++i){const float px=plot.getRight()-plot.getWidth()*(static_cast<float>(cachedCount-i)-.5f)/512.f;const float py=plot.getY()+plot.getHeight()*historyDb[i][k];if(i==0)path.startNewSubPath(px,py);else path.lineTo(px,py);}}
    }
    void timerCallback() override {if(isShowing())refreshNow();}
    static void text(juce::Graphics& g,const juce::String& s,juce::Rectangle<int> r,juce::Justification j=juce::Justification::centredLeft){g.drawFittedText(s,r,j,1);}
    static float db(float v) noexcept{return v>0.f&&std::isfinite(v)?std::clamp(20.f*std::log10(v),-72.f,12.f):-72.f;}
    float read(const char* id,float fallback=0.f)const noexcept {auto* v=processor.apvts.getRawParameterValue(id);return v?v->load(std::memory_order_relaxed):fallback;}
    inline static const std::array<juce::Colour,3> colours{theme::electricBlue,theme::cyan,juce::Colour(0xffffad55)};
    inline static constexpr std::array<const char*,3> names{"LOW","MID","HIGH"};
    SynthCatProcessor& processor;const bool adjustable;
    std::unique_ptr<Control> mix,low,high;HostToggleButton bypass{"BYPASS"};State::ButtonAttachment bypassAttachment;
    juce::TextButton historyExpand;bool historyExpanded=false;
    HostComboBox phaseChoice;juce::ComboBox policyChoice;juce::Label phaseStatus;std::unique_ptr<State::ComboBoxAttachment> phaseAttachment,policyAttachment;
    std::array<juce::TextButton,3> tabs;std::array<std::unique_ptr<Page>,3> pages;unsigned selected=0;
    Presentation presentation;bool presentationValid=false,pathsDirty=true;std::uint64_t pathBuilds=0;
    bool live=false,seen=false;std::uint64_t lastEnd=0;double lastUpdate=0.;dynamics::ThreeBandHistory::Snapshot history;
    std::array<std::array<float,3>,dynamics::ThreeBandHistory::capacity> historyDb{};
    std::array<juce::Path,3> paths;std::uint64_t cachedEnd=0;unsigned cachedCount=0;
    juce::Rectangle<int> title,status,cross,meters,graph,controlsArea;
};
} // namespace synthcat::gui
