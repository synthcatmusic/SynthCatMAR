#include "LimiterPanel.h"
#include "../../PluginProcessor.h"
#include "../../Parameters.h"
#include "../Theme/Colours.h"
#include <cmath>

namespace synthcat::gui
{
    namespace pid=synthcat::params::id;
    namespace t=synthcat::theme;
    namespace
    {
        constexpr std::array<const char*,6> ids{pid::outputGain,pid::limiterDrive,pid::limiterCeiling,
            pid::limiterLookahead,pid::limiterRelease,pid::limiterStereoLink};
        constexpr std::array<const char*,6> names{"PRE-LIM GAIN (dB)","DRIVE (dB)","CEILING (dBTP)",
            "LOOKAHEAD (ms)","RELEASE (ms)","STEREO LINK (%)"};
        constexpr std::array<const char*,6> tips{
            "Legacy Output Gain automation. Applied before the limiter, including during local bypass.",
            "Additional gain into the limiter only. Bypassed with the limiter.",
            "Requested true-peak ceiling; the finite reconstruction guard uses a safety margin.",
            "Interpolated anticipation windows. Fixed 20 ms reservation keeps host latency constant.",
            "Time constant for gain recovery. The control is smoothed during changes.",
            "Primary gain linking; the final reconstruction guard applies common stereo gain."};
        void setup(juce::Label& l,const juce::String& s,bool strong=false)
        {
            l.setText(s,juce::dontSendNotification);
            l.setFont(juce::Font(juce::FontOptions(strong?15.f:11.f)));
            l.setColour(juce::Label::textColourId,strong?t::text:t::textDim);
            l.setJustificationType(juce::Justification::centredLeft);
            l.setInterceptsMouseClicks(false,false);
        }
        float db(float gain) noexcept
        {return juce::Decibels::gainToDecibels(gain,-120.f);}
        juce::String level(float gain)
        {return gain>0.f?juce::String(db(gain),1):juce::String("-inf");}
    }
    LimiterPanel::LimiterPanel(SynthCatProcessor& p):processor(p)
    {
        setComponentID("limiter_panel");
        setup(title,"TRUE PEAK LIMITER",true);
        setup(status,"NO AUDIO");status.setComponentID("limiter_status");
        setup(note,"Output Trim is in the left panel. Peaks are master sample peaks, pre-monitor.");
        setup(grLabel,"GAIN REDUCTION  --");grLabel.setComponentID("limiter_gr");
        setup(peakLabel,"MASTER PEAK  --");peakLabel.setComponentID("limiter_master_peak");
        bypass.setComponentID(pid::limiterBypass);
        bypass.setTooltip("Local bypass removes drive, limiting and peak guard; Output Trim remains active.");
        for(auto* child:{static_cast<juce::Component*>(&title),static_cast<juce::Component*>(&status),
                         static_cast<juce::Component*>(&note),static_cast<juce::Component*>(&grLabel),
                         static_cast<juce::Component*>(&peakLabel),static_cast<juce::Component*>(&bypass)})
            addAndMakeVisible(child);
        bypassAttachment=std::make_unique<State::ButtonAttachment>(p.apvts,pid::limiterBypass,bypass);
        for(std::size_t i=0;i<count;++i)
        {
            auto& k=knobs[i];
            k.setComponentID(ids[i]);k.setName(names[i]);k.setTooltip(tips[i]);
            k.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
            k.setTextBoxStyle(juce::Slider::TextBoxBelow,false,78,20);
            k.setRotaryParameters(juce::degreesToRadians(225.f),juce::degreesToRadians(495.f),true);
            setup(labels[i],names[i]);labels[i].setJustificationType(juce::Justification::centred);
            addAndMakeVisible(labels[i]);addAndMakeVisible(k);
            attachments[i]=std::make_unique<State::SliderAttachment>(p.apvts,ids[i],k);
            if(const auto* param=p.apvts.getParameter(ids[i]))
                k.setDoubleClickReturnValue(true,param->convertFrom0to1(param->getDefaultValue()));
        }
    }

    void LimiterPanel::visibilityChanged()
    {
        if(isVisible())
        {
            sawAdvance=false;lastEnd=0;
            refreshNow();startTimerHz(60);
        }
        else stopTimer();
    }
    void LimiterPanel::resized()
    {
        auto area=getLocalBounds().reduced(12);
        auto top=area.removeFromTop(30);
        bypass.setBounds(top.removeFromRight(100).reduced(2));
        status.setBounds(top.removeFromRight(juce::jmin(200,top.getWidth()/2)).reduced(3));
        title.setBounds(top);
        note.setBounds(area.removeFromBottom(24));
        area.removeFromBottom(4);
        auto stats=area.removeFromBottom(94);
        grLabel.setBounds(stats.removeFromTop(24));
        grArea=stats.removeFromTop(26).reduced(0,4);
        peakLabel.setBounds(stats.removeFromTop(26));
        area.removeFromBottom(8);
        const int half=area.getHeight()/2;
        for(int row=0;row<2;++row)
        {
            auto line=row==0?area.removeFromTop(half):area;
            for(int col=0;col<3;++col)
            {
                auto cell=line.removeFromLeft(line.getWidth()/(3-col)).reduced(3);
                const auto i=static_cast<std::size_t>(row*3+col);
                labels[i].setBounds(cell.removeFromTop(20));
                knobs[i].setBounds(cell);
            }
        }
    }
    void LimiterPanel::refreshNow()
    {
        using F=synthcat::dsp::ProcessingModule;
        const auto flags=processor.limiterOutputStatus();
        const double now=juce::Time::getMillisecondCounterHiRes();
        const bool got=processor.readLimiterHistory(*scratch)&&scratch->count>0;
        if(got&&scratch->end!=lastEnd)
        {
            // Require an advance after the first snapshot; a stopped host
            // may have retained old bins before this editor was opened.
            if(lastEnd!=0)sawAdvance=true;
            lastEnd=scratch->end;lastUpdateMs=now;
        }
        const bool recent=got&&sawAdvance&&now-lastUpdateMs<500.;
        juce::String state;
        if((flags&F::Unavailable)!=0)state="UNAVAILABLE";
        else if((flags&F::GlobalBypass)!=0)state="GLOBAL BYPASS";
        else if((flags&(F::LocalTransition|F::RoutingTransition|F::Settling))!=0)state="TRANSITION";
        else if((flags&F::LocalBypass)!=0)state="BYPASSED";
        else if(flags==F::Wet)state="ACTIVE";
        else state="NO AUDIO";
        if(!recent&&(flags&F::Unavailable)==0)state+=" / HOLD";
        status.setText(state,juce::dontSendNotification);
        status.setColour(juce::Label::textColourId,flags==F::Wet&&recent?t::cyan:t::warning);
        grValid=false;
        if(got)
        {
            const auto& bin=scratch->bins[scratch->count-1];
            peakLabel.setText("MASTER PEAK  "+level(bin.outputPeak)+" dBFS"+(recent?"":"  (held)"),juce::dontSendNotification);
            if(recent&&flags==F::Wet&&bin.flags==F::Wet)
            {
                grValid=true;reductionDb=juce::jmax(0.f,-db(bin.lastTotalGain));
                grLabel.setText("GAIN REDUCTION  -"+juce::String(reductionDb,1)+" dB   /   BIN MAX  -"+
                                juce::String(juce::jmax(0.f,-db(bin.totalGain)),1)+" dB",juce::dontSendNotification);
            }
        }
        else peakLabel.setText("MASTER PEAK  --",juce::dontSendNotification);
        if(!grValid)grLabel.setText("GAIN REDUCTION  --",juce::dontSendNotification);
        repaint(grArea);
    }
    void LimiterPanel::paint(juce::Graphics& g)
    {
        const auto b=getLocalBounds().toFloat();
        g.setColour(t::panel);g.fillRoundedRectangle(b,8.f);
        g.setColour(t::panelEdge);g.drawRoundedRectangle(b.reduced(.5f),8.f,1.f);
        const auto r=grArea.toFloat();
        if(r.isEmpty())return;
        g.setColour(t::background);g.fillRoundedRectangle(r,4.f);
        if(grValid)
        {
            const float width=r.getWidth()*juce::jlimit(0.f,1.f,reductionDb/24.f);
            if(width>0.f){g.setColour(t::warning);g.fillRoundedRectangle(r.withTrimmedLeft(r.getWidth()-width),4.f);}
        }
    }
}
