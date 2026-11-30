#pragma once
#include "../../PluginProcessor.h"
#include "../Theme/Colours.h"
#include <array>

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
        addAndMakeVisible(bypass); addAndMakeVisible(detector);
        bypassAttachment=std::make_unique<State::ButtonAttachment>(p.apvts,params::id::compressorBypass,bypass);
        detectorAttachment=std::make_unique<State::ComboBoxAttachment>(p.apvts,params::id::compressorDetector,detector);
        for(std::size_t i=0;i<ids.size();++i)
        {
            auto& k=knobs[i]; k.setComponentID(ids[i]); k.setName(names[i]); k.setTooltip(names[i]);
            k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle(juce::Slider::TextBoxBelow,false,78,20);
            k.setRotaryParameters(juce::degreesToRadians(225.f),juce::degreesToRadians(495.f),true);
            auto& l=labels[i]; l.setText(names[i],juce::dontSendNotification);
            l.setJustificationType(juce::Justification::centred); l.setFont(juce::Font(juce::FontOptions(11.f)));
            l.setInterceptsMouseClicks(false,false); addAndMakeVisible(l); addAndMakeVisible(k);
            attachments[i]=std::make_unique<State::SliderAttachment>(p.apvts,ids[i],k);
            if(const auto* param=p.apvts.getParameter(ids[i])) k.setDoubleClickReturnValue(true,param->convertFrom0to1(param->getDefaultValue()));
        }
        setVisible(false);
    }
    ~CompressorPanel() override {stopTimer();}
    void visibilityChanged() override
    {
        if(isVisible()) { lastSequence=0; sawAdvance=false; refreshNow(); startTimerHz(30); }
        else { stopTimer(); valid=false; sawAdvance=false; }
    }
    int refreshIntervalMs() const noexcept {return isTimerRunning()?getTimerInterval():0;}
    bool hasLiveReduction() const noexcept {return valid;}
    dynamics::CompressorTelemetry::Snapshot displayedReduction() const noexcept {return snapshot;}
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
        curve.configure(48000.,{read(ids[0],-18),read(ids[1],2),read(ids[2],6),10,100});
        repaint();
    }
    void resized() override
    {
        auto a=getLocalBounds().reduced(12); auto top=a.removeFromTop(28);
        bypass.setBounds(top.removeFromRight(88)); detector.setBounds(top.removeFromRight(84).reduced(2,2));
        titleArea=top; statusArea=a.removeFromTop(22); noteArea=a.removeFromBottom(22);
        auto graph=a.removeFromTop(juce::roundToInt(a.getHeight()*.46f));
        grArea=graph.removeFromRight(132).reduced(4,0); plotArea=graph.reduced(3,0); a.removeFromTop(6);
        for(int row=0;row<2;++row)
        {
            auto strip=a.removeFromTop(row==0?a.getHeight()/2:a.getHeight());
            for(int col=0;col<4;++col)
            {
                auto cell=strip.removeFromLeft(strip.getWidth()/(4-col)).reduced(3,1);
                const auto i=static_cast<std::size_t>(row*4+col);
                labels[i].setBounds(cell.removeFromTop(17)); knobs[i].setBounds(cell);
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
        g.drawFittedText(global?"GLOBAL BYPASS REQUESTED":local?"LOCAL BYPASS REQUESTED":routing?"ROUTING TRANSITION":"INTERNAL WET GR / BEFORE MIX",statusArea,juce::Justification::centredLeft,1);
        drawCurve(g);drawReduction(g);
        g.setColour(t::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
        g.drawFittedText("Static target excludes timing, makeup and mix. GR is internal, not output.",noteArea,juce::Justification::centredLeft,1);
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
    void timerCallback() override {if(isShowing())refreshNow();}
    void drawCurve(juce::Graphics& g)
    {
        namespace t=synthcat::theme;
        g.setColour(t::background);g.fillRoundedRectangle(plotArea.toFloat(),4.f);
        auto a=plotArea.reduced(8);auto title=a.removeFromTop(16);
        g.setColour(t::textDim);g.setFont(juce::Font(juce::FontOptions(10.f)));
        g.drawText("STATIC TRANSFER / dBFS",title,juce::Justification::centredLeft);
        auto graph=a.withTrimmedLeft(30).withTrimmedBottom(17).withTrimmedRight(10).toFloat();
        const auto px=[&](double db){return graph.getX()+graph.getWidth()*static_cast<float>((db+80.)/80.);};
        const auto py=[&](double db){return graph.getBottom()-graph.getHeight()*static_cast<float>((db+80.)/80.);};
        for(int db=-80;db<=0;db+=20)
        {
            const float x=px(db),y=py(db);
            g.setColour(t::panelEdge);g.drawVerticalLine(juce::roundToInt(x),graph.getY(),graph.getBottom());g.drawHorizontalLine(juce::roundToInt(y),graph.getX(),graph.getRight());
            g.setColour(t::textDim);g.drawText(juce::String(db),juce::roundToInt(graph.getX())-29,juce::roundToInt(y)-5,25,11,juce::Justification::centredRight);
            g.drawText(juce::String(db),juce::roundToInt(x)-12,juce::roundToInt(graph.getBottom())+3,24,12,juce::Justification::centred);
        }
        g.setColour(t::textDim.withAlpha(.6f));g.drawLine(px(-80),py(-80),px(0),py(0));
        juce::Path path;
        for(int i=0;i<=160;++i)
        {
            const double in=-80.+.5*i, out=in+curve.targetGainDb(in);
            if(i==0)path.startNewSubPath(px(in),py(out));else path.lineTo(px(in),py(out));
        }
        juce::Graphics::ScopedSaveState save(g);g.reduceClipRegion(graph.toNearestInt());
        g.setColour(t::cyan);g.strokePath(path,juce::PathStrokeType(2.f));
    }
    void drawReduction(juce::Graphics& g)
    {
        namespace t=synthcat::theme;
        g.setColour(t::background);g.fillRoundedRectangle(grArea.toFloat(),4.f);
        auto a=grArea.reduced(8);g.setFont(juce::Font(juce::FontOptions(10.f)));g.setColour(t::textDim);
        g.drawText("WET GR / dB",a.removeFromTop(16),juce::Justification::centred);
        g.drawText(valid?"LIVE":lastSequence?"WAIT / HOLD":"NO DATA",a.removeFromBottom(14),juce::Justification::centred);
        auto values=a.removeFromBottom(16);a.removeFromLeft(20);values.removeFromLeft(20);
        const auto scale=a;const int w=a.getWidth()/2;
        for(int c=0;c<2;++c)
        {
            auto track=a.removeFromLeft(w).reduced(6,0).toFloat();
            const float db=c==0?snapshot.leftDb:snapshot.rightDb;
            g.setColour(t::track);g.fillRect(track);
            if(valid){g.setColour(t::warning);g.fillRect(track.withHeight(track.getHeight()*juce::jlimit(0.f,1.f,db/24.f)));}
            g.setColour(t::text);g.drawFittedText(valid?juce::String(db,1):"--",values.removeFromLeft(values.getWidth()/(2-c)),juce::Justification::centred,1);
            g.setColour(t::text);g.drawText(c==0?"L":"R",track.toNearestInt().withHeight(12),juce::Justification::centred);
        }
        g.setColour(t::textDim);
        for(int db:{0,12,24})g.drawText(juce::String(db),grArea.getX()+3,juce::roundToInt(scale.getY()+scale.getHeight()*db/24.f)-5,23,11,juce::Justification::centredLeft);
    }
    SynthCatProcessor& processor;
    juce::ToggleButton bypass{"BYPASS"};juce::ComboBox detector;
    std::array<juce::Slider,8> knobs;std::array<juce::Label,8> labels;
    std::unique_ptr<State::ButtonAttachment> bypassAttachment;
    std::unique_ptr<State::ComboBoxAttachment> detectorAttachment;
    std::array<std::unique_ptr<State::SliderAttachment>,8> attachments;
    dynamics::CompressorCore curve;
    dynamics::CompressorTelemetry::Snapshot snapshot;
    std::uint32_t lastSequence=0;double lastUpdate=0.;bool valid=false,sawAdvance=false;
    juce::Rectangle<int> titleArea,statusArea,noteArea,plotArea,grArea;
};
}
