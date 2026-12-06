#pragma once
#include "../../PluginProcessor.h"
#include "InstanceManagerModel.h"
#include "../Theme/Colours.h"
#include <functional>

namespace synthcat::gui {
// Dedicated, view-only message-thread panel. Sharing lives in the processor;
// closing this panel or editor never implicitly opts out of a chosen group.
class FineQInstancePanel final : public juce::Component {
    using R=dsp::InstanceSpectrumRegistry;
    using M=InstanceManagerModel;
public:
    explicit FineQInstancePanel(SynthCatProcessor& p):processor(p){
        setComponentID("eq_instance_panel");setTitle("FineQ Instance Manager");
        setInterceptsMouseClicks(true,true);
        group.setComponentID("eq_instance_group");group.setTitle("Session sharing group");
        group.addItem("Off",1);
        for(unsigned i=1;i<=R::maxGroup;++i)group.addItem("Group "+juce::String(int(i)),int(i+1));
        group.setSelectedId(1,juce::dontSendNotification);
        group.setTooltip("Explicit opt-in. Choose the same group in each instance to compare. Same process and plug-in only; groups are not host project IDs.");
        group.onChange=[this]{const int id=group.getSelectedId();if(id>0)setGroup(unsigned(id-1));};
        peer.setComponentID("eq_instance_peer");peer.setTitle("Choose remote instance");
        peer.onClick=[this]{choosePeer();};
        overlay.setComponentID("eq_instance_overlay");overlay.setTooltip("Show shared full-chain POST traces on the EQ graph, using its right dBFS axis.");
        overlay.onClick=[this]{changed();};
        collisions.setComponentID("eq_instance_collisions");collisions.setTooltip("Potential spectral overlap, not a perceptual masking measurement.");
        collisions.setToggleState(true,juce::dontSendNotification);collisions.onClick=[this]{changed();};
        close.setComponentID("eq_instance_close");close.onClick=[this]{if(onClose)onClose();};
        for(auto* c:std::array<juce::Component*,5>{&group,&peer,&overlay,&collisions,&close})addAndMakeVisible(c);
    }
    std::function<void()> onClose,onChanged;
    void setOpen(bool show){
        setVisible(show);
        if(show){group.setSelectedId(int(processor.requestedInstanceGroup()+1),juce::dontSendNotification);poll(true);}
    }
    bool setGroup(unsigned g){
        if(!processor.requestInstanceGroup(g))return false;
        group.setSelectedId(int(g+1),juce::dontSendNotification);poll(true);changed();return true;
    }
    bool selectPeer(R::Id id){
        poll(true);const bool ok=model.select(id,R::Clock::now());syncPeer();changed();return ok;
    }
    void setOverlay(bool show){overlay.setToggleState(show,juce::dontSendNotification);poll(true);changed();}
    bool overlayActive() const noexcept {return overlay.getToggleState()&&scopeCurrent();}
    bool scopeCurrent() const noexcept {
        const auto& v=model.membership();
        return v.member&&v.group==processor.requestedInstanceGroup()&&v.local.id==processor.instanceIdentity();
    }
    const M& viewModel() const noexcept{return model;}
    void poll(bool force=false){
        if(!force&&!isVisible()&&!overlay.getToggleState())return;
        const auto now=R::Clock::now();
        if(!force&&now<nextPoll)return;
        nextPoll=now+std::chrono::milliseconds(100);
        model.refresh(processor.requestedInstanceGroup(),processor.readInstanceGroup(),R::Clock::now());
        syncPeer();
        if(isVisible())repaint();
    }
    void resized() override {
        auto a=getLocalBounds().reduced(10);
        auto top=a.removeFromTop(25);close.setBounds(top.removeFromRight(58).reduced(1,1));titleBounds=top;
        auto tools=a.removeFromTop(28);
        group.setBounds(tools.removeFromLeft(juce::jmin(114,tools.getWidth()/4)).reduced(1,2));
        overlay.setBounds(tools.removeFromRight(juce::jmin(96,tools.getWidth()/3)).reduced(1,1));
        collisions.setBounds(tools.removeFromRight(juce::jmin(106,tools.getWidth()/2)).reduced(1,1));
        peer.setBounds(tools.reduced(3,2));
        statusBounds=a.removeFromTop(20);legendBounds=a.removeFromTop(18);
        footBounds=a.removeFromBottom(18);
        plot=a.withTrimmedLeft(34).withTrimmedBottom(17).withTrimmedRight(8).toFloat();
    }
    void paint(juce::Graphics& g) override {
        const auto bg=getLocalBounds().toFloat();
        g.setColour(theme::panel);g.fillRect(bg);g.setColour(theme::panelEdge);g.drawRoundedRectangle(bg.reduced(.5f),5.f,1.f);
        g.setColour(theme::text);g.setFont(juce::Font(juce::FontOptions(15.f).withStyle("Bold")));
        g.drawFittedText("INSTANCE MANAGER",titleBounds,juce::Justification::centredLeft,1);
        g.setFont(juce::Font(juce::FontOptions(11.f)));
        g.setColour(theme::textDim);g.drawFittedText(statusText(),statusBounds,juce::Justification::centredLeft,1);
        auto legend=legendBounds;
        g.setColour(theme::cyan);g.drawFittedText("Local POST",legend.removeFromLeft(90),juce::Justification::centredLeft,1);
        g.setColour(remoteColour());g.drawFittedText("Remote POST",legend.removeFromLeft(102),juce::Justification::centredLeft,1);
        g.setColour(theme::warning);g.drawFittedText("Potential overlap",legend,juce::Justification::centredLeft,1);
        g.setColour(theme::textDim);g.drawFittedText("Same process / group | peak dBFS | not sample-synchronous",footBounds,juce::Justification::centredLeft,1);
        if(plot.isEmpty())return;
        g.setColour(theme::background);g.fillRoundedRectangle(plot,4.f);
        const auto x=[&](double hz){return plot.getX()+plot.getWidth()*float(std::log(hz/20.)/std::log(1000.));};
        for(int db=0;db>=-100;db-=20){
            const auto y=plot.getY()+plot.getHeight()*float(-db/100.);
            g.setColour(theme::panelEdge);g.drawHorizontalLine(juce::roundToInt(y),plot.getX(),plot.getRight());
            g.setColour(theme::textDim);g.drawText(juce::String(db),juce::roundToInt(plot.getX())-32,juce::roundToInt(y)-6,28,12,juce::Justification::centredRight);
        }
        for(int hz:{20,50,100,200,500,1000,2000,5000,10000,20000}){
            const auto px=x(hz);g.setColour(theme::panelEdge);g.drawVerticalLine(juce::roundToInt(px),plot.getY(),plot.getBottom());
            g.setColour(theme::textDim);g.drawText(hz>=1000?juce::String(hz/1000)+"k":juce::String(hz),juce::roundToInt(px)-15,juce::roundToInt(plot.getBottom())+1,30,14,juce::Justification::centred);
        }
        drawShared(g,plot,x);
    }
    // Same physical frequency mapping and dBFS axis as the caller supplies;
    // no EQ gain interpretation, no hit targets and no parameter editing.
    template<class X> void drawShared(juce::Graphics& g,juce::Rectangle<float> area,X x) const {
        if(area.isEmpty()||!scopeCurrent())return;
        const auto now=R::Clock::now();
        const auto fresh=[&](const R::Entry& e){return e.fresh&&e.captured<=now&&e.captured>=now-R::freshness;};
        const auto& a=model.localSpectrum();const auto& b=model.remoteSpectrum();
        juce::Graphics::ScopedSaveState clip(g);g.reduceClipRegion(area.getSmallestIntegerContainer());
        const auto& o=model.collision();
        if(collisions.getToggleState()&&fresh(a)&&fresh(b)&&o.status==dsp::InstanceSpectralOverlap::Status::comparable){
            const double half=std::pow(1000.,.5/(R::points-1));
            const double minHz=4.*std::max(a.spectrum.sampleRate/a.spectrum.fftSize,b.spectrum.sampleRate/b.spectrum.fftSize);
            const double maxHz=.5*std::min(a.spectrum.sampleRate,b.spectrum.sampleRate);
            for(unsigned i=0;i<R::points;++i)if(o.points[i].comparable&&o.points[i].score>=dsp::InstanceSpectralOverlap::highlightThreshold){
                const auto f=R::frequency(i);
                const auto l=x(std::max({20.,minHz,f/half})),r=x(std::min({20000.,maxHz,f*half}));
                if(r>l){g.setColour(theme::warning.withAlpha(.20f*o.points[i].score));g.fillRect(juce::Rectangle<float>(l,area.getY(),r-l,area.getHeight()));}
            }
        }
        const auto trace=[&](const R::Entry& e,juce::Colour c){
            if(!fresh(e))return;
            juce::Path path;bool started=false;
            for(unsigned i=0;i<R::points;++i){
                const auto f=R::frequency(i);if(f>e.spectrum.sampleRate*.5)break;
                const float y=area.getY()+area.getHeight()*std::clamp(-e.spectrum.db[i]/100.f,0.f,1.f);
                if(!started){path.startNewSubPath(x(f),y);started=true;}else path.lineTo(x(f),y);
            }
            g.setColour(c.withAlpha(.9f));g.strokePath(path,juce::PathStrokeType(1.6f));
        };
        trace(a,theme::cyan);trace(b,remoteColour());
    }
    static juce::Colour remoteColour() noexcept{return juce::Colour(0xffad8de8);}
private:
    void changed(){repaint();if(onChanged)onChanged();}
    juce::String idText(R::Id id) const{return "Instance "+juce::String(static_cast<juce::uint64>(id));}
    void syncPeer(){
        const auto id=model.selection();const auto label=id?idText(id):juce::String("Select instance");
        if(peer.getButtonText()!=label)peer.setButtonText(label);
        peer.setEnabled(scopeCurrent()&&model.membership().peers.count>0);
    }
    juce::String statusText() const {
        if(!processor.requestedInstanceGroup())return "Sharing off. Select a group to opt in.";
        if(!scopeCurrent())return "Joining group / waiting for prepare or registry space";
        const auto& v=model.membership();
        auto s="Group "+juce::String(int(v.group))+" | Local "+idText(v.local.id)+" | ";
        switch(model.status()){
            case M::Status::empty:return s+"No peers";
            case M::Status::choosePeer:return s+juce::String(int(v.peers.count))+" peers; choose one";
            case M::Status::waiting:return s+"Waiting for fresh POST data";
            case M::Status::unavailable:return s+"Comparison unavailable (resolution / age)";
            case M::Status::ready:return s+"Overlap peak "+juce::String(model.collision().peakScore,2)+" / 1";
            default:return s+"Waiting";
        }
    }
    void choosePeer(){
        poll(true);if(!scopeCurrent())return;
        const auto& v=model.membership();const auto local=v.local.id;const auto scope=v.group;
        std::array<R::Id,R::capacity> ids{};juce::PopupMenu menu;
        menu.addItem(1,"None",true,model.selection()==0);
        for(unsigned i=0;i<v.peers.count;++i){
            ids[i]=v.peers.entries[i].id;
            menu.addItem(int(i+2),idText(ids[i])+(v.peers.entries[i].fresh?"":" (waiting)"),true,ids[i]==model.selection());
        }
        juce::Component::SafePointer<FineQInstancePanel> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&peer),[safe,ids,local,scope](int result){
            if(!safe||!safe->isVisible()||result<=0)return;
            safe->poll(true);
            const auto& current=safe->model.membership();
            if(current.local.id!=local||current.group!=scope)return;
            if(result==1)safe->selectPeer(0);
            else if(unsigned(result-2)<ids.size()&&ids[unsigned(result-2)])safe->selectPeer(ids[unsigned(result-2)]);
        });
    }
    SynthCatProcessor& processor;M model;
    R::Time nextPoll{};
    juce::ComboBox group;
    juce::TextButton peer{"Select instance"},close{"Close"};
    juce::ToggleButton overlay{"EQ overlay"},collisions{"Overlap"};
    juce::Rectangle<int> titleBounds,statusBounds,legendBounds,footBounds;
    juce::Rectangle<float> plot;
};
} // namespace synthcat::gui
