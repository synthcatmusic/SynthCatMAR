#include "ThreeBandPanel.h"
namespace synthcat::gui {
void ThreeBandPanel::paint(juce::Graphics& g){
    namespace t=theme;
    g.setColour(t::panel);g.fillRoundedRectangle(getLocalBounds().toFloat(),8.f);g.setColour(t::panelEdge);g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(.5f),8.f,1.f);
    if(g.clipRegionIntersects(title)){
        g.setColour(t::text);g.setFont(juce::Font(juce::FontOptions(15.f).withStyle("Bold")));text(g,"MULTIBAND COMPRESSOR",title);
    }
    g.setFont(juce::Font(juce::FontOptions(10.f)));
    if(g.clipRegionIntersects(status)){
        g.setColour(presentation.unavailable||presentation.globalBypass||presentation.localBypass?t::warning:t::textDim);
        text(g,presentation.unavailable?"UNAVAILABLE / DRY":presentation.globalBypass?"GLOBAL BYPASS REQUESTED":presentation.localBypass?"LOCAL BYPASS REQUESTED":"ACTIVE / INTERNAL METERS",status,juce::Justification::centredRight);
    }
    if(g.clipRegionIntersects(cross)){
        auto a=cross;g.setColour(t::textDim);
        if(presentation.unavailable){g.setColour(t::warning);text(g,"CROSSOVER UNAVAILABLE (44.1–192 kHz supported)",a);}
        else {
        auto modeLabel=a.removeFromTop(12);if(presentation.audition){g.setColour(t::warning);text(g,"SOLO/MUTE CHANGES OUTPUT",modeLabel.removeFromRight(modeLabel.getWidth()/2),juce::Justification::centredRight);g.setColour(t::textDim);}
        text(g,presentation.switching?"SWITCHING / REQUESTED CUTS":presentation.adjustableActive?"MINIMUM PHASE / TARGET CUTS":"LINEAR PHASE / FIXED CUTS 180 / 2500 Hz",modeLabel);auto plot=a.toFloat();
        const auto x=[&](float f){return plot.getX()+plot.getWidth()*std::log(std::clamp(f,20.f,20000.f)/20.f)/std::log(1000.f);};
        const std::array<float,4> edges{plot.getX(),x(presentation.lowCut),x(presentation.highCut),plot.getRight()};
        for(unsigned k=0;k<3;++k){auto r=juce::Rectangle<float>(edges[k],plot.getY(),edges[k+1]-edges[k],plot.getHeight()).reduced(1,0);g.setColour(colours[k].withAlpha(k==selected?.9f:.55f));g.fillRoundedRectangle(r,3.f);}
        }
    }
    if(g.clipRegionIntersects(meters)){
        g.setColour(t::background);g.fillRoundedRectangle(meters.toFloat(),4.f);auto a=meters.reduced(5,2);g.setColour(t::textDim);text(g,"SAMPLE PEAK IN / OUT (dBFS)  |  INTERNAL GR (dB)",a.removeFromTop(12));
        for(unsigned k=0;k<3;++k){auto r=a.removeFromTop(a.getHeight()/static_cast<int>(3-k));g.setColour(colours[k]);text(g,names[k],r.removeFromLeft(36));auto gr=r.removeFromRight(66);auto in=r.removeFromLeft(r.getWidth()/2);const auto b=live?history.bins[history.count-1][k]:dynamics::ThreeBandHistory::Band{};
            const auto meter=[&](juce::Rectangle<int> z,float v){auto label=z.removeFromRight(47);auto bar=z.reduced(2,2).toFloat();g.setColour(t::track);g.fillRect(bar);const auto level=db(v);if(live){g.setColour(colours[k]);g.fillRect(bar.withWidth(bar.getWidth()*std::clamp((level+60.f)/60.f,0.f,1.f)));}g.setColour(t::text);text(g,live?juce::String(level,1):"--",label,juce::Justification::centredRight);};
            meter(in,b.inputPeak);meter(r,b.outputPeak);g.setColour(t::text);text(g,live?juce::String(std::min(0.f,db(b.minGain)),1):"--",gr,juce::Justification::centredRight);}
    }
    if(!g.clipRegionIntersects(graph))return;
    g.setColour(t::background);g.fillRoundedRectangle(graph.toFloat(),4.f);auto a=graph.reduced(5,3);g.setColour(t::textDim);auto header=a.removeFromTop(20);header.removeFromRight(86);g.setFont(juce::Font(juce::FontOptions(11.f)));text(g,presentation.unavailable?"GAIN REDUCTION / UNAVAILABLE":live?"GAIN REDUCTION / 5.12 s":"GAIN REDUCTION / WAITING FOR LIVE AUDIO",header);g.setFont(juce::Font(juce::FontOptions(10.f)));
    const auto plot=graphPlot();if(plot.isEmpty())return;
    for(int d:{0,6,12,24}){const float y=plot.getY()+plot.getHeight()*static_cast<float>(d)/24.f;g.setColour(t::textDim.withAlpha(.35f));g.drawHorizontalLine(juce::roundToInt(y),plot.getX(),plot.getRight());g.setColour(t::textDim);text(g,juce::String(-d),{a.getX(),juce::roundToInt(y)-5,23,10});}
    for(int seconds=5;seconds>=0;--seconds){const float x=plot.getRight()-plot.getWidth()*static_cast<float>(seconds)/5.12f;
        g.setColour(t::textDim.withAlpha(.22f));g.drawVerticalLine(juce::roundToInt(x),plot.getY(),plot.getBottom());g.setColour(t::textDim);
        const int left=std::clamp(juce::roundToInt(x)-12,graph.getX()+4,graph.getRight()-29);text(g,juce::String(-seconds)+"s",{left,juce::roundToInt(plot.getBottom())+3,25,11},juce::Justification::centred);}
    if(!live||!history.count||!g.clipRegionIntersects(plot.toNearestInt()))return;
    juce::Graphics::ScopedSaveState clip(g);if(!g.reduceClipRegion(plot.toNearestInt()))return;
    ensurePaths();
    for(unsigned k=0;k<3;++k){g.setColour(colours[k]);g.strokePath(paths[k],juce::PathStrokeType(k==selected?1.8f:1.f));}
}
} // namespace synthcat::gui
