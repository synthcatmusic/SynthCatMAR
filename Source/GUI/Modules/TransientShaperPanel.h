#pragma once
#include "../../PluginProcessor.h"
#include "../Components/LabelledKnob.h"
#include "../Theme/Colours.h"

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
        setVisible(false);
    }
    ~TransientShaperPanel() override {stopTimer();}
    void visibilityChanged() override {
        valid=false;advanced=false;lastSequence=0;snapshot={};
        if(isVisible()){refreshNow();startTimerHz(30);}else stopTimer();
    }
    int refreshIntervalMs() const noexcept {return isTimerRunning()?getTimerInterval():0;}
    bool hasLiveGain() const noexcept {return valid;}
    dynamics::TransientShaperTelemetry::Snapshot displayedGain() const noexcept {return snapshot;}
    void refreshNow() {
        const auto now=juce::Time::getMillisecondCounterHiRes();
        dynamics::TransientShaperTelemetry::Snapshot next;
        if(processor.readTransientTelemetry(next)) {
            if(next.sequence!=lastSequence){advanced=advanced||lastSequence!=0;lastSequence=next.sequence;lastUpdate=now;}
            snapshot=next;valid=advanced&&now-lastUpdate<=500.;
        }else{valid=false;advanced=false;lastSequence=0;snapshot={};}
        repaint(statusArea);repaint(meterArea);
    }
    void resized() override {
        auto a=getLocalBounds().reduced(12);auto top=a.removeFromTop(28);
        bypass.setBounds(top.removeFromRight(88));titleArea=top;statusArea=a.removeFromTop(24);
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
    float read(const char* id) const noexcept {const auto* p=processor.apvts.getRawParameterValue(id);return p?p->load(std::memory_order_relaxed):0.f;}
    void timerCallback() override {if(isShowing())refreshNow();}
    SynthCatProcessor& processor;
    LabelledKnob attack,sustain,mix;
    juce::ToggleButton bypass{"BYPASS"};
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;
    dynamics::TransientShaperTelemetry::Snapshot snapshot;
    bool valid=false,advanced=false;
    std::uint32_t lastSequence=0;
    double lastUpdate=0.;
    juce::Rectangle<int> titleArea,statusArea,meterArea;
};
} // namespace synthcat::gui
