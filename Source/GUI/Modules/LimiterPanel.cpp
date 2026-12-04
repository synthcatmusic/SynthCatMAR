#include "LimiterPanel.h"
#include "../../PluginProcessor.h"
#include "../../DSP/Chain/ProcessingModule.h"
#include "../../Parameters.h"
#include "../../DSP/Limiter/LimiterPresets.h"
#include "../Theme/Colours.h"
#include <cmath>

namespace synthcat::gui
{
    namespace pid=synthcat::params::id;
    namespace t=synthcat::theme;
    namespace
    {
        constexpr int customPresetId=100;
        constexpr std::array<const char*,4> presetIds{pid::limiterCeiling,pid::limiterLookahead,
            pid::limiterRelease,pid::limiterStereoLink};
        constexpr std::array<const char*,6> ids{pid::outputGain,pid::limiterDrive,pid::limiterCeiling,
            pid::limiterLookahead,pid::limiterRelease,pid::limiterStereoLink};
        constexpr std::array<const char*,6> names{"PRE-LIM dB","DRIVE dB","CEILING dBTP",
            "LOOK ms","RELEASE ms","LINK %"};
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
        setup(presetLabel,"RESPONSE PRESET");
        presetSelector.setComponentID("limiter_preset");
        presetSelector.addItem("Custom",customPresetId);
        presetSelector.setItemEnabled(customPresetId,false);
        for(std::size_t i=0;i<synthcat::dsp::limiterPresets.size();++i)
            presetSelector.addItem(synthcat::dsp::limiterPresets[i].name,static_cast<int>(i+1));
        presetSelector.onChange=[this]{applyPreset(presetSelector.getSelectedId());};
        addAndMakeVisible(presetLabel);addAndMakeVisible(presetSelector);
        setup(status,"NO AUDIO");status.setComponentID("limiter_status");
        setup(note,"Gray: driven input   Cyan: master   Pink: ceiling   Amber: GR   Red: guard   Shade: bypass/mix");
        note.setInterceptsMouseClicks(true,false);
        note.setTooltip("Input is the aligned driven wet candidate, even in bypass. Master peaks are measured before monitor audition. Ceiling and gain reduction are shown only for fully wet intervals. Orange is total gain reduction and red is the independently measured guard reduction (bin extrema, not additive).");
        setup(historyStatus,"HISTORY / WAITING");historyStatus.setComponentID("limiter_history_status");
        timeScale.setComponentID("limiter_history_scale");
        timeScale.addItem("1 s",1);timeScale.addItem("3 s",3);timeScale.addItem("10 s",10);
        timeScale.setSelectedId(3,juce::dontSendNotification);
        timeScale.onChange=[this]{windowSeconds=static_cast<unsigned>(timeScale.getSelectedId());updatePlot();};
        freeze.setComponentID("limiter_history_freeze");
        freeze.setTooltip("Freeze the displayed history only. Audio and numerical meters remain live.");
        freeze.setEnabled(false);
        freeze.onClick=[this]{setHistoryFrozen(freeze.getToggleState());};
        addAndMakeVisible(historyStatus);addAndMakeVisible(timeScale);addAndMakeVisible(freeze);
        setup(grLabel,"GAIN REDUCTION  --");grLabel.setComponentID("limiter_gr");
        setup(peakLabel,"MASTER PEAK  --");peakLabel.setComponentID("limiter_master_peak");
        peakLabel.setInterceptsMouseClicks(true,false);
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
        refreshPreset();
    }

    void LimiterPanel::applyPreset(int id)
    {
        const auto* preset=synthcat::dsp::limiterPresetForId(id);
        if(preset==nullptr){refreshPreset(true);return;}
        std::array<juce::RangedAudioParameter*,4> params{};
        // Check the whole parameter set before writing any value.
        for(std::size_t i=0;i<params.size();++i)
        {
            params[i]=processor.apvts.getParameter(presetIds[i]);
            if(params[i]==nullptr){refreshPreset(true);return;}
        }
        auto batch=processor.parameterHistory.batch();
        for(std::size_t i=0;i<params.size();++i)
        {
            auto* p=params[i];
            const float normalized=p->convertTo0to1(preset->values[i]);
            if(std::abs(p->getValue()-normalized)<1.e-7f)continue;
            p->beginChangeGesture();
            p->setValueNotifyingHost(normalized);
            p->endChangeGesture();
        }
        // Only explicit user selection writes parameters. Timer refresh is
        // read-only, so host automation and state restoration are not overwritten.
        refreshPreset(true);
    }

    void LimiterPanel::refreshPreset(bool force)
    {
        // ComboBox delivers popup selection asynchronously. A timer tick may
        // arrive after its selected ID changes but before onChange is called.
        // Leave that pending user selection alone; only applyPreset writes.
        if(!force && presetSelector.getSelectedId()!=lastReflectedPreset)return;
        std::array<float,4> values{};
        for(std::size_t i=0;i<values.size();++i)
        {
            const auto* p=processor.apvts.getRawParameterValue(presetIds[i]);
            if(p==nullptr)
            {
                lastReflectedPreset=customPresetId;
                presetSelector.setSelectedId(customPresetId,juce::dontSendNotification);return;
            }
            values[i]=p->load(std::memory_order_relaxed);
        }
        const int matched=synthcat::dsp::matchLimiterPreset(values);
        const int selected=matched==0?customPresetId:matched;
        lastReflectedPreset=selected;
        if(presetSelector.getSelectedId()!=selected)
            presetSelector.setSelectedId(selected,juce::dontSendNotification);
        const auto* preset=synthcat::dsp::limiterPresetForId(matched);
        presetSelector.setTooltip(juce::String(preset?preset->description:"Custom response settings.")
            +" Changes only ceiling, lookahead, release and stereo link; gain staging and bypass are preserved.");
    }

    void LimiterPanel::visibilityChanged()
    {
        if(isVisible())
        {
            sawAdvance=false;lastEnd=0;live->count=0;updatePlot();
            refreshNow();startTimerHz(60);
        }
        else stopTimer();
    }
    void LimiterPanel::resized()
    {
        auto area=getLocalBounds().reduced(12);
        auto top=area.removeFromTop(28);
        bypass.setBounds(top.removeFromRight(92).reduced(2));
        status.setBounds(top.removeFromRight(juce::jmin(192,top.getWidth()/2)).reduced(3));
        title.setBounds(top);
        auto presetRow=area.removeFromTop(26);
        presetLabel.setBounds(presetRow.removeFromLeft(115));
        presetSelector.setBounds(presetRow.removeFromLeft(juce::jmin(220,presetRow.getWidth())).reduced(2));
        // Keep all six parameters visible and give the history the remaining height.
        auto controls=area.removeFromTop(juce::jlimit(94,145,area.getHeight()/4));
        for(std::size_t i=0;i<count;++i)
        {
            auto cell=controls.removeFromLeft(controls.getWidth()/static_cast<int>(count-i)).reduced(2);
            labels[i].setBounds(cell.removeFromTop(18));knobs[i].setBounds(cell);
        }
        auto stats=area.removeFromBottom(65);
        grLabel.setBounds(stats.removeFromTop(20));
        grArea=stats.removeFromTop(19).reduced(0,3);
        peakLabel.setBounds(stats.removeFromTop(22));
        note.setBounds(area.removeFromBottom(19));
        auto bar=area.removeFromTop(25);
        freeze.setBounds(bar.removeFromRight(88).reduced(2));
        timeScale.setBounds(bar.removeFromRight(68).reduced(2));
        historyStatus.setBounds(bar);
        plotArea=area.reduced(0,3);
        updatePlot();
    }

    void LimiterPanel::setHistoryFrozen(bool enabled)
    {
        if(enabled&&!historyFrozen)
        {
            if(live->count>0)*frozen=*live;
            else enabled=false;
        }
        historyFrozen=enabled;
        freeze.setToggleState(enabled,juce::dontSendNotification);
        updatePlot();
        refreshNow();
    }

    void LimiterPanel::updatePlot()
    {
        plot.update(isHistoryFrozen()?*frozen:*live,windowSeconds,
                    static_cast<unsigned>(juce::jmax(0,plotArea.getWidth()-46)));
        repaint(plotArea);
    }

    void LimiterPanel::refreshNow()
    {
        refreshPreset();
        using F=synthcat::dsp::ProcessingModule;
        static_assert(static_cast<unsigned>(F::Wet)==LimiterHistoryPlot::wetFlag,"History flag contract");
        const auto flags=processor.limiterOutputStatus();
        const double now=juce::Time::getMillisecondCounterHiRes();
        const bool got=processor.readLimiterHistory(*scratch,true);
        bool changed=false;
        if((flags&F::Unavailable)!=0)
        {
            changed=live->count!=0;live->count=0;sawAdvance=false;lastEnd=0;
        }
        else if(got)
        {
            if(scratch->count==0)
            {
                changed=live->count!=0;live->count=0;sawAdvance=false;lastEnd=0;
            }
            else
            {
                changed=scratch->end!=live->end||scratch->count!=live->count||
                        scratch->secondsPerBin!=live->secondsPerBin;
                if(scratch->end!=lastEnd)
                {
                    if(lastEnd!=0)sawAdvance=true;
                    lastEnd=scratch->end;lastUpdateMs=now;
                }
                scratch.swap(live);
            }
        }
        // On a contended read retain the last coherent graph, not partial data.
        const bool recent=live->count>0&&sawAdvance&&now-lastUpdateMs<500.&&
                          (flags&F::Unavailable)==0;
        if(changed&&!isHistoryFrozen())updatePlot();
        freeze.setEnabled(live->count>0||isHistoryFrozen());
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
        juce::String hist=isHistoryFrozen()?"FROZEN":recent?"LIVE":live->count>0?"HELD":"WAITING";
        hist+="  |  WINDOW GR MAX ";
        hist+=plot.hasWet?juce::String(db(plot.windowMinGain),1)+" dB":juce::String("--");
        historyStatus.setText(hist,juce::dontSendNotification);
        historyStatus.setColour(juce::Label::textColourId,isHistoryFrozen()||!recent?t::warning:t::text);
        grValid=false;
        if(live->count>0)
        {
            const auto& bin=live->bins[live->count-1];
            if(recent&&flags==F::Wet&&bin.flags==F::Wet)
            {
                grValid=true;reductionDb=juce::jmax(0.f,-db(bin.lastTotalGain));
                grLabel.setText("GAIN REDUCTION  "+juce::String(-reductionDb,1)+" dB   /   BIN MAX  "+
                                juce::String(db(bin.totalGain),1)+" dB",juce::dontSendNotification);
            }
        }
        // Same sole message-thread reader as the loudness panel. Copying the
        // latest mailbox slot does not consume the data for the other view.
        processor.getMetering().readSnapshot(meter);
        juce::String peaks="MASTER PEAK  ";
        peaks+=live->count>0?level(live->bins[live->count-1].outputPeak)+" dBFS":juce::String("--");
        peaks+="   /   TP HOLD ";
        if(meter.sequence!=0&&(flags&F::Unavailable)==0&&live->count>0)
        {
            const auto tp=meter.numChannels==2?std::max(meter.truePeakHoldDb[0],meter.truePeakHoldDb[1]):meter.truePeakHoldDb[0];
            peaks+=std::isfinite(tp)?juce::String(tp,1)+" dBTP":juce::String("-inf dBTP");
        }
        else peaks+="--";
        if(!recent&&live->count>0)peaks+=" (held)";
        peakLabel.setText(peaks,juce::dontSendNotification);
        peakLabel.setTooltip("Master sample peak in the latest history bin; true-peak hold from existing master metering since reset, not the limiter detector or a window maximum.");
        if(!grValid)grLabel.setText("GAIN REDUCTION  --",juce::dontSendNotification);
        repaint(grArea);
    }

    void LimiterPanel::drawHistory(juce::Graphics& g)
    {
        auto outer=plotArea.toFloat();
        if(outer.getWidth()<100.f||outer.getHeight()<80.f)return;
        g.setColour(t::background);g.fillRoundedRectangle(outer,5.f);
        auto a=outer.reduced(6.f);
        auto time=a.removeFromBottom(15.f);
        a.removeFromLeft(34.f);
        time.removeFromLeft(34.f);
        auto gr=a.removeFromBottom(a.getHeight()*.30f);
        a.removeFromBottom(5.f);
        const auto y=[&](float v){return a.getY()+(24.f-juce::jlimit(-60.f,24.f,v))*a.getHeight()/84.f;};
        const auto gy=[&](float gain){return gr.getY()+juce::jlimit(0.f,24.f,-db(gain))*gr.getHeight()/24.f;};
        g.setFont(juce::Font(juce::FontOptions(10.f)));
        for(int tick:{24,12,0,-12,-24,-36,-48,-60})
        {
            const float yy=y(static_cast<float>(tick));
            g.setColour(t::panelEdge);g.drawHorizontalLine(juce::roundToInt(yy),a.getX(),a.getRight());
            g.setColour(t::textDim);g.drawText(juce::String(tick),juce::Rectangle<float>(outer.getX()+2,yy-6,32,12).toNearestInt(),juce::Justification::centredRight);
        }
        for(int tick:{0,12,24})
        {
            const float yy=gr.getY()+static_cast<float>(tick)*gr.getHeight()/24.f;
            g.setColour(t::panelEdge);g.drawHorizontalLine(juce::roundToInt(yy),gr.getX(),gr.getRight());
            g.setColour(t::textDim);g.drawText(juce::String(-tick),juce::Rectangle<float>(outer.getX()+2,yy-6,32,12).toNearestInt(),juce::Justification::centredRight);
        }
        const double seconds=plot.count?plot.seconds:static_cast<double>(windowSeconds);
        for(int i=0;i<=4;++i)
        {
            const float xx=a.getX()+a.getWidth()*static_cast<float>(i)/4.f;
            g.setColour(t::panelEdge);g.drawVerticalLine(juce::roundToInt(xx),a.getY(),gr.getBottom());
            g.setColour(t::textDim);
            auto textArea=juce::Rectangle<float>(xx-24,time.getY(),48,time.getHeight());
            if(i==0)textArea.setX(a.getX());else if(i==4)textArea.setX(a.getRight()-48.f);
            g.drawText(juce::String(-seconds*(4-i)/4.,1)+"s",textArea.toNearestInt(),
                       i==0?juce::Justification::centredLeft:i==4?juce::Justification::centredRight:juce::Justification::centred);
        }
        if(plot.count==0)
        {
            g.setColour(t::textDim);g.drawFittedText("Waiting for audio history",a.toNearestInt(),juce::Justification::centred,1);
            return;
        }
        juce::Path input,output,ceiling,shade,reduction,guard;
        const float w=a.getWidth()/static_cast<float>(plot.count);
        for(unsigned i=0;i<plot.count;++i)
        {
            const auto& v=plot.columns[i];if(!v.present)continue;
            const float x=a.getX()+w*static_cast<float>(i);
            if(!v.wet())shade.addRectangle(x,a.getY(),w,gr.getBottom()-a.getY());
            const float yi=y(db(v.input)),yo=y(db(v.output));
            if(yi<a.getBottom())input.addRectangle(x,yi,w,a.getBottom()-yi);
            if(yo<a.getBottom())output.addRectangle(x,yo,w,a.getBottom()-yo);
            if(!v.wet())continue;
            const float hi=y(db(v.ceilingMax)),lo=y(db(v.ceilingMin));
            // Integer-aligned bounds prevent a subpixel 1 px band from
            // being antialiased away. Preserve the full automated range;
            // even a stationary ceiling gets two solid device-independent px.
            const int plotTop=static_cast<int>(std::ceil(a.getY()));
            const int plotBottom=static_cast<int>(std::floor(a.getBottom()));
            if(plotBottom-plotTop>=2)
            {
                const int left=juce::roundToInt(x);
                const int right=juce::roundToInt(a.getX()+w*static_cast<float>(i+1));
                const int top=juce::jlimit(plotTop,plotBottom-2,static_cast<int>(std::floor(hi)));
                const int bottom=juce::jlimit(top+2,plotBottom,static_cast<int>(std::ceil(lo)));
                if(right>left)ceiling.addRectangle(static_cast<float>(left),static_cast<float>(top),
                    static_cast<float>(right-left),static_cast<float>(bottom-top));
            }
            const float total=gy(v.totalGain)-gr.getY(),extra=gy(v.guardGain)-gr.getY();
            if(total>0.f)reduction.addRectangle(x,gr.getY(),w,total);
            if(extra>0.f)guard.addRectangle(x,gr.getY(),w,extra);
        }
        g.setColour(t::textDim.withAlpha(.32f));g.fillPath(input);
        g.setColour(t::cyan.withAlpha(.62f));g.fillPath(output);
        g.setColour(t::textDim.withAlpha(.18f));g.fillPath(shade);
        g.setColour(juce::Colour(0xfffb7185));g.fillPath(ceiling);
        g.setColour(t::warning.withAlpha(.85f));g.fillPath(reduction);
        g.setColour(t::overload.withAlpha(.65f));g.fillPath(guard);
    }

    void LimiterPanel::paint(juce::Graphics& g)
    {
        const auto b=getLocalBounds().toFloat();
        g.setColour(t::panel);g.fillRoundedRectangle(b,8.f);
        g.setColour(t::panelEdge);g.drawRoundedRectangle(b.reduced(.5f),8.f,1.f);
        drawHistory(g);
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
