#pragma once
#include "FineQInspectorContext.h"
#include "../Components/HostParameterControl.h"
#include "../../DSP/EQ/EQHostParameters.h"
#include "GUI/Theme/Colours.h"
namespace synthcat::gui {
// Message-thread-only inspector. Owns no DSP objects, uses the existing IDs.
class EQInspector final : public juce::Component {
    using Param=juce::RangedAudioParameter;
    using APVTS=juce::AudioProcessorValueTreeState;
    using Scope=EQEditScope;
    struct Row {
        EQEditKey key; int page;juce::Label label;std::unique_ptr<juce::Component> control;Param* gesture=nullptr;
        Row(EQEditKey k,int p):key(k),page(p){}
    };
public:
    explicit EQInspector(APVTS& s,std::function<void()> changed):state(s),onEdit(std::move(changed)) {
        setComponentID("eq_inspector");setTitle("EQ advanced controls");
        page.setComponentID("eq_inspector_page");page.setTitle("EQ inspector page");page.addItem("Selected band",5);page.addSeparator();page.addItemList({"Band (all)","Dynamic (all)","Spectral regions","Engine"},1);page.setSelectedId(5,juce::dontSendNotification);
        region.setComponentID("eq_region_select");region.setTitle("Spectral region");for(unsigned i=0;i<eq::slotCount;++i)region.addItem("Region "+juce::String(i+1),static_cast<int>(i+1));region.setSelectedId(1,juce::dontSendNotification);
        body.setComponentID("eq_inspector_body");view.setComponentID("eq_inspector_view");addAndMakeVisible(page);addChildComponent(region);addAndMakeVisible(view);view.setViewedComponent(&body,false);view.setScrollBarsShown(true,false);
        contextHeading.setFont(juce::Font(juce::FontOptions(11.f)));contextHeading.setColour(juce::Label::textColourId,theme::textDim);contextHeading.setText("Select a band",juce::dontSendNotification);addChildComponent(contextHeading);
        page.onChange=[this]{endGestures();syncRows();resized();view.setViewPosition(0,0);};
        region.onChange=[this]{endGestures();regionIndex=static_cast<unsigned>(std::max(1,region.getSelectedId())-1);syncRows();};
        addChoice(1,{Scope::band,eq::placement},{"Stereo","Left","Right","Mid","Side"});addSlider(1,{Scope::band,eq::shelf});addSlider(1,{Scope::band,eq::order});
        addToggle(2,{Scope::band,eq::dynamic});addChoice(2,{Scope::band,eq::source},{"Internal","Pre","External"});addChoice(2,{Scope::band,eq::detector},{"Peak","RMS"});
        for(unsigned f:{eq::threshold,eq::ratio,eq::knee,eq::attack,eq::release,eq::range,eq::rms})addSlider(2,{Scope::band,f});
        addToggle(2,{Scope::band,eq::autoThreshold});addToggle(2,{Scope::band,eq::autoTiming});
        addToggle(3,{Scope::spectral,eq::spEnabled});addChoice(3,{Scope::spectral,eq::spSource},{"Internal","Pre","External"});
        for(unsigned f=eq::spLow;f<eq::spFieldCount;++f)addSlider(3,{Scope::spectral,f});
        addChoice(4,{Scope::engine,eq::linearResolution},{"Low","Medium","High"});addChoice(4,{Scope::engine,eq::linearPartition},{"128","256","512"});
        addToggle(4,{Scope::engine,eq::spectralEnabled});addChoice(4,{Scope::engine,eq::spectralFFT},{"1024","2048","4096","8192"});addChoice(4,{Scope::engine,eq::spectralOverlap},{"50%","75%","87.5%"});
        syncRows();
    }
    ~EQInspector() override {endGestures();view.setViewedComponent(nullptr,false);}
    Param* parameterForControl(const juce::Component& c) const {
        for(const auto& row:rows)if(row->control.get()==&c)return parameter(row->key);
        return nullptr;
    }
    void endGestures(){for(auto& r:rows)end(*r);}
    void sync(const eq::FixedHostControls& c,unsigned b,unsigned ch,bool selected){
        if(b>=eq::slotCount)return;
        const auto next=fineq::contextualInspectorRows(c,b,selected);
        const bool changed=b!=bandIndex||selected!=hasSelection||next!=contextRows;
        if(changed)endGestures();
        bandIndex=b;controls=c;channels=ch;hasSelection=selected;contextRows=next;
        const auto mode=c.nodeModes[b]!=0.f?"Spectral":c.base.bands[b][eq::dynamic]!=0.f?"Dynamic":"Static";
        contextHeading.setText(selected?juce::String("Band ")+juce::String(b+1)+" | "+mode:"Select a band",juce::dontSendNotification);
        syncRows();
        if(changed&&page.getSelectedId()==5){resized();view.setViewPosition(0,0);}
    }
    void resized() override {
        auto r=getLocalBounds().reduced(3);page.setBounds(r.removeFromTop(25));r.removeFromTop(4);
        const auto p=page.getSelectedId();region.setVisible(p==3);region.setBounds(p==3?r.removeFromTop(25):juce::Rectangle<int>{});if(p==3)r.removeFromTop(4);
        juce::ScopedValueSetter<bool> guard(syncing,true);
        contextHeading.setVisible(p==5);contextHeading.setBounds(p==5?r.removeFromTop(20):juce::Rectangle<int>{});
        view.setBounds(r);int n=0;for(auto& row:rows)if(rowActive(*row))++n;
        const int w=std::max(1,r.getWidth()-view.getScrollBarThickness());body.setSize(w,n*30);
        int y=0;for(auto& row:rows){const bool active=rowActive(*row);row->label.setVisible(active);row->control->setVisible(active);if(active){juce::Rectangle<int> a(0,y,w,28);row->label.setBounds(a.removeFromLeft(std::min(106,w/2)));row->control->setBounds(a.reduced(2,1));y+=30;}else{row->label.setBounds({});row->control->setBounds({});}}
    }
private:
    bool rowActive(const Row& r) const noexcept {
        return page.getSelectedId()==5?r.key.scope==Scope::band&&r.key.field<eq::fieldCount&&contextRows[r.key.field]:r.page==page.getSelectedId();
    }
    static juce::String id(EQEditKey k){const auto prefix=k.scope==Scope::band?"eq_adv_":k.scope==Scope::spectral?"eq_region_":"eq_engine_";return juce::String(prefix)+inspectorSpec(k)->id;}
    Param* parameter(EQEditKey k) const {switch(k.scope){case Scope::band:return state.getParameter(eq::bandParameterId(bandIndex,k.field));case Scope::spectral:return state.getParameter(eq::spectralParameterId(regionIndex,k.field));case Scope::engine:return state.getParameter(eq::fixedFields[k.field].id);}return nullptr;}
    float value(EQEditKey k) const noexcept {switch(k.scope){case Scope::band:return controls.base.bands[bandIndex][k.field];case Scope::spectral:return controls.spectral[regionIndex][k.field];case Scope::engine:return controls.global[k.field];}return 0;}
    Row& add(int p,EQEditKey k,std::unique_ptr<juce::Component> c){auto row=std::make_unique<Row>(k,p);const auto* spec=inspectorSpec(k);row->label.setText(k.scope==Scope::engine?juce::String(spec->name).fromFirstOccurrenceOf("EQ ",false,false):juce::String(spec->name),juce::dontSendNotification);row->label.setFont(juce::Font(juce::FontOptions(11.f)));row->label.setColour(juce::Label::textColourId,theme::textDim);row->label.setTooltip(spec->name);c->setComponentID(id(k));c->setTitle(spec->name);row->control=std::move(c);body.addChildComponent(row->label);body.addChildComponent(*row->control);rows.push_back(std::move(row));return *rows.back();}
    void addChoice(int p,EQEditKey k,const juce::StringArray& items){auto c=std::make_unique<HostComboBox>();auto* ptr=c.get();ptr->addItemList(items,1);auto& row=add(p,k,std::move(c));ptr->onChange=[this,&row,ptr]{if(ptr->getSelectedId()>0)edit(row,static_cast<float>(ptr->getSelectedId()-1));};}
    void addToggle(int p,EQEditKey k){auto c=std::make_unique<HostToggleButton>("On");auto* ptr=c.get();auto& row=add(p,k,std::move(c));ptr->onClick=[this,&row,ptr]{edit(row,ptr->getToggleState()?1.f:0.f);};}
    void addSlider(int p,EQEditKey k){auto c=std::make_unique<HostSlider>();auto* ptr=c.get();const auto& f=*inspectorSpec(k);ptr->setSliderStyle(juce::Slider::LinearHorizontal);ptr->setTextBoxStyle(juce::Slider::TextBoxRight,false,69,22);ptr->setRange(f.lo,f.hi,f.step);ptr->setTextValueSuffix(juce::String(f.unit)==":1"?":1":juce::String(f.unit).isEmpty()?"":" "+juce::String(f.unit));ptr->setDoubleClickReturnValue(true,f.initial);
        if(k.scope==Scope::band&&k.field==eq::order)ptr->setTooltip("Filter order; notch/band pass use even orders, all pass uses integer orders.");
        if(k.scope==Scope::spectral&&(k.field==eq::spLow||k.field==eq::spHigh))ptr->setTooltip("Region limits are ordered; only the edited boundary is changed.");
        if(k.scope==Scope::spectral&&(k.field==eq::spRadius||k.field==eq::spGuard))ptr->setTooltip("Guard must be less than radius; only the edited field is changed.");
        if(f.step==0&&f.initial>f.lo&&f.initial<f.hi)ptr->setSkewFactorFromMidPoint(f.initial);
        auto& row=add(p,k,std::move(c));ptr->onDragStart=[this,&row]{begin(row);};ptr->onDragEnd=[this,&row]{end(row);};ptr->onValueChange=[this,&row,ptr]{edit(row,static_cast<float>(ptr->getValue()));};}
    void begin(Row& r){if(syncing||!rowActive(r)||!r.control->isEnabled())return;if(!r.gesture)if(auto* p=parameter(r.key)){p->beginChangeGesture();r.gesture=p;}}
    static void end(Row& r){if(auto* p=r.gesture){p->endChangeGesture();r.gesture=nullptr;}}
    void edit(Row& r,float requested){if(syncing||!rowActive(r)||!r.control->isEnabled())return;float v=0;if(!inspectorValue(controls,r.key,bandIndex,regionIndex,channels,requested,v)){syncRows();return;}const bool own=!r.gesture;begin(r);if(auto* p=r.gesture){
        auto normalized=p->convertTo0to1(v);
        // Low/High use different skew factors. A valid physical endpoint can
        // round-trip to the wrong side of its paired boundary in float.
        if(r.key.scope==Scope::spectral&&(r.key.field==eq::spLow||r.key.field==eq::spHigh)){
            const bool low=r.key.field==eq::spLow;
            const float boundary=controls.spectral[regionIndex][low?eq::spHigh:eq::spLow];
            const auto ordered=[&]{const auto actual=p->convertFrom0to1(normalized);return std::isfinite(actual)&&(low?actual<=boundary:actual>=boundary);};
            for(unsigned i=0;i<32&&!ordered();++i)normalized=std::nextafter(normalized,low?0.f:1.f);
            if(!ordered()){if(own)end(r);syncRows();return;}
        }
        p->setValueNotifyingHost(normalized);
    }if(own)end(r);if(onEdit)onEdit();}
    void syncRows(){juce::ScopedValueSetter<bool> guard(syncing,true);for(auto& row:rows){auto& r=*row;const auto v=value(r.key);const bool spectral=controls.nodeModes[bandIndex]!=0.f;r.control->setEnabled(true);if(auto* c=dynamic_cast<juce::ComboBox*>(r.control.get())){c->setSelectedId(static_cast<int>(v)+1,juce::dontSendNotification);if(r.key.scope==Scope::band&&r.key.field==eq::placement)for(int i=1;i<=5;++i)c->setItemEnabled(i,channels==2||i<=2);}else if(auto* t=dynamic_cast<juce::ToggleButton*>(r.control.get())){t->setToggleState(v!=0,juce::dontSendNotification);if(r.key.scope==Scope::band&&r.key.field==eq::dynamic)t->setEnabled(v!=0||(controls.base.phase!=2&&controls.base.bands[bandIndex][eq::shape]<=2));}else if(auto* sl=dynamic_cast<juce::Slider*>(r.control.get()))sl->setValue(v,juce::dontSendNotification);
        if(r.key.scope==Scope::band){if(spectral&&!spectralInspectorEditable(r.key.field))r.control->setEnabled(false);if(r.key.field==eq::range){r.label.setText(spectral?"Spectral depth":"Range",juce::dontSendNotification);if(auto* slider=dynamic_cast<juce::Slider*>(r.control.get())){
            const double hi=spectral&&page.getSelectedId()==5?0.:30.;
            if(slider->getMaximum()!=hi){end(r);slider->setRange(-30.,hi,.1);slider->setValue(v,juce::dontSendNotification);}
            slider->setTooltip(spectral?"Attenuation only: -30 to 0 dB":"Dynamic gain range");
        }}}
    }}
    APVTS& state;std::function<void()> onEdit;juce::ComboBox page,region;juce::Label contextHeading;fineq::InspectorRows contextRows;bool hasSelection=false,syncing=false;juce::Component body;juce::Viewport view;std::vector<std::unique_ptr<Row>> rows;eq::FixedHostControls controls;unsigned bandIndex=0,regionIndex=0,channels=2;
};
}
