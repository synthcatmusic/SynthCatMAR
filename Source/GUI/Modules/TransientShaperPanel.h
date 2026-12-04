#pragma once
#include "../../PluginProcessor.h"
#include "../Components/LabelledKnob.h"
#include "../Theme/Colours.h"
#include "../../DSP/Dynamics/TransientShaperPresets.h"
#include <limits>

namespace synthcat::gui {
class TransientShaperPanel final : public juce::Component, private juce::Timer {
public:
    explicit TransientShaperPanel(SynthCatProcessor& p)
        : processor(p),
          attack(p.apvts,params::id::transientAttack,"ATTACK","Boost or soften onsets (-12 to +12 dB)."),
          sustain(p.apvts,params::id::transientSustain,"SUSTAIN","Boost or soften decays (-12 to +12 dB)."),
          mix(p.apvts,params::id::transientMix,"DRY / WET","Linear parallel mix (0 to 100%)."),
          bypassAttachment(p.apvts,params::id::transientBypass,bypass) {
        setComponentID("transient_shaper_panel");
        bypass.setComponentID(params::id::transientBypass);
        bypass.setTooltip("Warm bypass; the meter shows internal wet gain, not audible output.");
        addAndMakeVisible(attack);addAndMakeVisible(sustain);addAndMakeVisible(mix);addAndMakeVisible(bypass);
        historyButton.setComponentID("transient_history_view");
        historyButton.setTooltip("Show input/output sample extrema and internal gain history.");
        historyButton.onClick=[this]{showHistory=!showHistory;historyButton.setButtonText(showHistory?"METER":"HISTORY");timeScale.setVisible(showHistory);refreshNow();};
        timeScale.setComponentID("transient_history_scale");timeScale.addItem("1 s",1);timeScale.addItem("2 s",2);timeScale.addItem("5 s",5);
        timeScale.setSelectedId(2,juce::dontSendNotification);timeScale.onChange=[this]{repaint(meterArea);};
        addAndMakeVisible(historyButton);addChildComponent(timeScale);
        presetSelector.setComponentID("transient_preset");
        presetSelector.addItem("Custom",customPresetId);presetSelector.setItemEnabled(customPresetId,false);
        for(std::size_t i=0;i<dynamics::transientShaperPresets.size();++i)
            presetSelector.addItem(dynamics::transientShaperPresets[i].name,static_cast<int>(i+1));
        presetSelector.setTooltip("Factory starting point. Preserves bypass and other modules.");
        presetSelector.onChange=[this]{applyPreset(presetSelector.getSelectedId());};
        addAndMakeVisible(presetSelector);refreshPreset(true);
        setVisible(false);
    }
    ~TransientShaperPanel() override {stopTimer();}
    void visibilityChanged() override {
        valid=false;advanced=false;lastSequence=0;snapshot={};history.count=0;
        if(isVisible()){refreshNow();startTimerHz(30);}else stopTimer();
    }
    int refreshIntervalMs() const noexcept {return isTimerRunning()?getTimerInterval():0;}
    bool hasLiveGain() const noexcept {return valid;}
    dynamics::TransientShaperTelemetry::Snapshot displayedGain() const noexcept {return snapshot;}
    unsigned historyCount() const noexcept {return history.count;}
    bool isHistoryVisible() const noexcept {return showHistory;}
    void refreshNow() {
        const auto now=juce::Time::getMillisecondCounterHiRes();
        dynamics::TransientShaperTelemetry::Snapshot next;
        if(processor.readTransientTelemetry(next)) {
            if(next.sequence!=lastSequence){advanced=advanced||lastSequence!=0;lastSequence=next.sequence;lastUpdate=now;}
            snapshot=next;valid=advanced&&now-lastUpdate<=500.;
        }else{valid=false;advanced=false;lastSequence=0;snapshot={};}
        if(showHistory&&valid)processor.readTransientHistory(history,true);else history.count=0;
        refreshPreset(false);
        repaint(statusArea);repaint(meterArea);
    }
    void resized() override {
        auto a=getLocalBounds().reduced(12);auto top=a.removeFromTop(28);
        bypass.setBounds(top.removeFromRight(88));historyButton.setBounds(top.removeFromRight(78).reduced(2,2));timeScale.setBounds(top.removeFromRight(75).reduced(2,2));titleArea=top;statusArea=a.removeFromTop(24);
        presetSelector.setBounds(statusArea.removeFromRight(165).reduced(2,1));
        meterArea=a.removeFromTop(juce::roundToInt(a.getHeight()*.45f)).reduced(2,4);
        a.removeFromTop(8);
        attack.setBounds(a.removeFromLeft(a.getWidth()/3).reduced(4));
        sustain.setBounds(a.removeFromLeft(a.getWidth()/2).reduced(4));mix.setBounds(a.reduced(4));
    }
    void paint(juce::Graphics& g) override {
        namespace t=synthcat::theme;
        g.setColour(t::panel);g.fillRoundedRectangle(getLocalBounds().toFloat(),8.f);
        g.setColour(t::panelEdge);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),8.f,1.f);
        g.setColour(t::text);g.setFont(juce::Font(juce::FontOptions(15.f).withStyle("Bold")));
        g.drawFittedText("TRANSIENT SHAPER",titleArea,juce::Justification::centredLeft,1);
        const bool global=read(params::id::globalBypass)>=.5f,local=read(params::id::transientBypass)>=.5f,routing=processor.getChain().isTransitioning();
        g.setColour(global||local||routing?t::warning:t::textDim);g.setFont(juce::Font(juce::FontOptions(11.f)));
        g.drawFittedText(global?"GLOBAL BYPASS REQUESTED":local?"LOCAL BYPASS REQUESTED":routing?"ROUTING TRANSITION":"LINKED PEAK DETECTOR / ZERO ADDED LATENCY",statusArea,juce::Justification::centredLeft,1);
        if(showHistory){drawHistory(g);return;}
        g.setColour(t::background);g.fillRoundedRectangle(meterArea.toFloat(),4.f);
        auto a=meterArea.reduced(10);g.setColour(t::textDim);
        g.drawFittedText("INTERNAL WET GAIN / LATEST SEGMENT",a.removeFromTop(18),juce::Justification::centredLeft,1);
        g.drawFittedText(valid?"LIVE - BEFORE MIX / BYPASS":"WAITING FOR LIVE AUDIO",a.removeFromBottom(18),juce::Justification::centred,1);
        auto labels=a.removeFromBottom(20);auto track=a.reduced(8,4).toFloat();
        if(track.isEmpty())return;
        const auto x=[&](float db){return track.getX()+track.getWidth()*(db+24.f)/48.f;};
        g.setColour(t::track);g.fillRoundedRectangle(track,3.f);
        g.setColour(t::textDim);g.drawVerticalLine(juce::roundToInt(x(0.f)),track.getY(),track.getBottom());
        if(valid){
            const float lo=std::min(snapshot.minimumDb,0.f),hi=std::max(snapshot.maximumDb,0.f);
            g.setColour(t::warning);g.fillRect(juce::Rectangle<float>(x(lo),track.getY(),x(0.f)-x(lo),track.getHeight()));
            g.setColour(t::cyan);g.fillRect(juce::Rectangle<float>(x(0.f),track.getY(),x(hi)-x(0.f),track.getHeight()));
            g.setColour(t::text);g.drawVerticalLine(juce::roundToInt(x(snapshot.minimumDb)),track.getY(),track.getBottom());
            g.drawVerticalLine(juce::roundToInt(x(snapshot.maximumDb)),track.getY(),track.getBottom());
        }
        g.setColour(t::text);g.drawFittedText(valid?"MIN "+juce::String(snapshot.minimumDb,2)+" dB":"MIN --",labels.removeFromLeft(labels.getWidth()/3),juce::Justification::centredLeft,1);
        g.drawFittedText("0 dB",labels.removeFromLeft(labels.getWidth()/2),juce::Justification::centred,1);
        g.drawFittedText(valid?"MAX "+juce::String(snapshot.maximumDb,2)+" dB":"MAX --",labels,juce::Justification::centredRight,1);
    }
private:
    inline static constexpr int customPresetId=100;
    inline static constexpr std::array<const char*,3> presetIds{params::id::transientAttack,params::id::transientSustain,params::id::transientMix};
    void applyPreset(int id) {
        const auto* preset=dynamics::transientPresetForId(id);
        if(!preset){refreshPreset(true);return;}
        std::array<juce::RangedAudioParameter*,3> parameters{};
        for(std::size_t i=0;i<parameters.size();++i){
            parameters[i]=processor.apvts.getParameter(presetIds[i]);
            if(!parameters[i]){refreshPreset(true);return;}
        }
        auto batch=processor.parameterHistory.batch();
        for(std::size_t i=0;i<parameters.size();++i){
            auto* p=parameters[i];const auto v=p->convertTo0to1(preset->values[i]);
            if(std::abs(p->getValue()-v)<1.e-7f)continue;
            p->beginChangeGesture();p->setValueNotifyingHost(v);p->endChangeGesture();
        }
        refreshPreset(true);refreshNow();
    }
    void refreshPreset(bool force) {
        // Preserve a pending asynchronous ComboBox selection.
        if(!force&&presetSelector.getSelectedId()!=lastReflectedPreset)return;
        std::array<float,3> values{};
        for(std::size_t i=0;i<values.size();++i){
            const auto* p=processor.apvts.getRawParameterValue(presetIds[i]);
            values[i]=p?p->load(std::memory_order_relaxed):std::numeric_limits<float>::quiet_NaN();
        }
        const int matched=dynamics::matchTransientPreset(values);
        lastReflectedPreset=matched?matched:customPresetId;
        if(presetSelector.getSelectedId()!=lastReflectedPreset)
            presetSelector.setSelectedId(lastReflectedPreset,juce::dontSendNotification);
    }
    void drawHistory(juce::Graphics& g) {
        namespace t=synthcat::theme;
        g.setColour(t::background);g.fillRoundedRectangle(meterArea.toFloat(),4.f);
        auto a=meterArea.reduced(8);g.setColour(t::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
        g.drawFittedText("SAMPLE EXTREMA +/-1 / PRE-BYPASS",a.removeFromTop(15),juce::Justification::centredLeft,1);
        g.drawFittedText(juce::String(timeScale.getSelectedId())+" s / "+(valid&&history.count?"LIVE":"NO LIVE DATA")+" / GAIN +/-24 dB PRE-MIX",a.removeFromBottom(15),juce::Justification::centredRight,1);
        const auto span=history.secondsPerBin>0.?static_cast<unsigned>(std::clamp(std::round(timeScale.getSelectedId()/history.secondsPerBin),2.,512.)):2u;
        const auto first=history.count>span?history.count-span:0u;
        for(unsigned lane=0;lane<3;++lane){
            auto row=a.removeFromTop(a.getHeight()/static_cast<int>(3-lane));
            auto label=row.removeFromLeft(44);g.setColour(t::textDim);
            g.drawFittedText(lane==0?"IN":lane==1?"OUT":"GAIN dB",label,juce::Justification::centredLeft,1);
            auto plot=row.reduced(1,2).toFloat();if(plot.isEmpty())continue;
            g.setColour(t::track);g.fillRect(plot);g.setColour(t::textDim.withAlpha(.5f));g.drawHorizontalLine(juce::roundToInt(plot.getCentreY()),plot.getX(),plot.getRight());
            juce::Graphics::ScopedSaveState clip(g);g.reduceClipRegion(plot.toNearestInt());
            const float scale=lane==2?24.f:1.f;
            const auto y=[&](float v){return plot.getCentreY()-std::clamp(v/scale,-1.f,1.f)*plot.getHeight()*.5f;};
            const float step=plot.getWidth()/static_cast<float>(span);
            for(unsigned i=first;i<history.count;++i){
                const auto& b=history.bins[i];const float x=plot.getRight()-step*(history.count-i-.5f);
                const float lo=b[2*lane],hi=b[2*lane+1];
                const auto bar=[&](float low,float high){const float w=std::max(1.f,step);g.fillRect(x-w*.5f,y(high),w,std::max(1.f,y(low)-y(high)));};
                if(lane==2){
                    if(lo<0.f){g.setColour(t::warning);bar(lo,std::min(hi,0.f));}
                    if(hi>=0.f){g.setColour(t::cyan);bar(std::max(lo,0.f),hi);}
                }else{g.setColour(lane==0?t::electricBlue:t::cyan);bar(lo,hi);}
            }
        }
    }
    float read(const char* id) const noexcept {const auto* p=processor.apvts.getRawParameterValue(id);return p?p->load(std::memory_order_relaxed):0.f;}
    void timerCallback() override {if(isShowing())refreshNow();}
    SynthCatProcessor& processor;
    LabelledKnob attack,sustain,mix;
    juce::ComboBox presetSelector;int lastReflectedPreset=0;
    juce::ToggleButton bypass{"BYPASS"};
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;
    dynamics::TransientShaperTelemetry::Snapshot snapshot;
    dynamics::TransientShaperHistory::Snapshot history;
    juce::TextButton historyButton{"HISTORY"};juce::ComboBox timeScale;bool showHistory=false;
    bool valid=false,advanced=false;
    std::uint32_t lastSequence=0;
    double lastUpdate=0.;
    juce::Rectangle<int> titleArea,statusArea,meterArea;
};
} // namespace synthcat::gui
