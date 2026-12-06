#include "PluginEditor.h"
#include "SynthCatTest.h"
#include "GUI/Modules/FineQTextLayoutCache.h"
#include <chrono>
#include <thread>
#include <cstdlib>
#include <typeinfo>
#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif
namespace {
// CPU time of the calling thread only (kernel+user); Windows accounting
// is quantised, so aggregate across pairs instead of inferring individual stalls.
std::optional<double> fineqThreadCpuMs(){
#if JUCE_WINDOWS
    FILETIME creation{},exitTime{},kernel{},user{};
    if(!::GetThreadTimes(::GetCurrentThread(),&creation,&exitTime,&kernel,&user))return {};
    const auto ticks=[](const FILETIME& t){
        return (std::uint64_t(t.dwHighDateTime)<<32)|std::uint64_t(t.dwLowDateTime);
    };
    return double(ticks(kernel)+ticks(user))*0.0001;
#else
    return {};
#endif
}
struct FineQSnapshotSample{
    double wallMs=0.,pixelReadMs=0.;
    std::optional<double> cpuMs;
    bool valid=false;
};
FineQSnapshotSample fineqSnapshot(synthcat::gui::EQPanel& panel,float scale,const juce::ImageType& type,bool cached){
    panel.useCachedTextForBenchmark(cached);
    const auto cpuStart=fineqThreadCpuMs();
    const auto start=std::chrono::steady_clock::now();
    auto image=panel.createComponentSnapshot(panel.getLocalBounds(),true,scale,type);
    const auto end=std::chrono::steady_clock::now();
    const auto cpuEnd=fineqThreadCpuMs();
    FineQSnapshotSample sample;
    sample.wallMs=std::chrono::duration<double,std::milli>(end-start).count();
    if(cpuStart&&cpuEnd&&*cpuEnd>=*cpuStart)sample.cpuMs=*cpuEnd-*cpuStart;
    sample.valid=image.isValid();
    if(sample.valid){
        const auto readStart=std::chrono::steady_clock::now();
        // One pixel may trigger a native image transfer; this is a readback
        // probe, not proof of GPU completion or a full image copy benchmark.
        const auto pixel=image.getPixelAt(image.getWidth()/2,image.getHeight()/2);
        sample.pixelReadMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-readStart).count();
        juce::ignoreUnused(pixel);
    }
    return sample;
}
class EQPanelRenderTests final:public synthcat::test::SynthCatTest {
public:EQPanelRenderTests():SynthCatTest("Phase 8.10a: automatic EQ panel offscreen"){}
void runTest() override {
 using namespace synthcat::eq;using M=SynthCatProcessor::ExperimentalMultiband;
 begin("Cached text layouts preserve native glyph rendering and invalidate exact keys");
 {
    synthcat::gui::fineq::TextLayoutCache cache;
    for(float scale:{1.f,1.25f,2.f}){
        for(bool fitted:{false,true}){
            const auto text=fitted?juce::String("Effective estimate L gold / R lavender | row power"):juce::String("24");
            for(int width:{16,96,230}){
                const juce::Rectangle<int> r(12,9,width,16);
                const auto a=r.toFloat();
                const auto align=juce::Justification(fitted?juce::Justification::centredLeft:juce::Justification::centred);
                juce::Image expected(juce::Image::ARGB,540,80,true),actual(juce::Image::ARGB,540,80,true);
                {
                    juce::Graphics g(expected);g.addTransform(juce::AffineTransform::scale(scale));
                    g.setFont(juce::Font(juce::FontOptions(10.f)));g.setColour(juce::Colours::white);
                    if(fitted)g.drawFittedText(text,r,align,1);else g.drawText(text,a,align);
                }
                {
                    juce::Graphics g(actual);g.addTransform(juce::AffineTransform::scale(scale));
                    g.setFont(juce::Font(juce::FontOptions(10.f)));g.setColour(juce::Colours::white);
                    const auto hit=cache.draw(g,text,a,align,fitted);expect(hit.has_value());
                }
                bool identical=true;
                for(int y=0;y<actual.getHeight()&&identical;++y)for(int x=0;x<actual.getWidth();++x)
                    if(actual.getPixelAt(x,y)!=expected.getPixelAt(x,y)){identical=false;break;}
                expect(identical,"cached and standard glyph pixels match");
            }
        }
    }
    juce::Image img(juce::Image::ARGB,200,70,true);juce::Graphics g(img);
    // JUCE defaults to 14 px: establish a genuinely different initial font.
    g.setFont(juce::Font(juce::FontOptions(10.f)));
    expectWithinAbsoluteError(g.getCurrentFont().getHeight(),10.f,.001f);
    const juce::Rectangle<float> a(0.f,0.f,16.f,16.f);
    const auto probe=[&](const char* text,juce::Rectangle<float> area,bool fitted=false){return cache.draw(g,text,area,juce::Justification::centred,fitted);};
    expect(probe("1",a)==std::optional<bool>(false));
    expect(probe("1",a.translated(.25f,1.f))==std::optional<bool>(true));
    expect(probe("2",a)==std::optional<bool>(false));
    expect(probe("2",a.withWidth(20.f))==std::optional<bool>(false));
    expect(probe("2",a.withWidth(20.f),true)==std::optional<bool>(false));
    expect(probe("2",a.withWidth(20.f),true)==std::optional<bool>(true),"unchanged fitted layout hits");
    const auto previousFont=g.getCurrentFont();
    g.setFont(juce::Font(juce::FontOptions(14.f)));
    expectWithinAbsoluteError(g.getCurrentFont().getHeight(),14.f,.001f);
    expect(!(g.getCurrentFont()==previousFont),"font genuinely changed");
    expect(probe("2",a.withWidth(20.f),true)==std::optional<bool>(false),"font change invalidates");
    expect(probe("2",a.withWidth(20.f),true)==std::optional<bool>(true),"new font layout reused");
    expect(!probe("2",a.translated(500.f,0.f)).has_value());
 }
 begin("Factory default does not expose experimental tab");
 {auto p=std::make_unique<SynthCatProcessor>();auto e=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());expect(e&&e->findChildWithID("eq_panel")==nullptr);}
 begin("Automatic EQ controls edit the selected APVTS band");
 logMessage("FineQ: constructing automatic processor");
 auto p=std::make_unique<SynthCatProcessor>(M::disabled,false,false,true);p->setRateAndBufferSizeDetails(48000.,257);
 logMessage("FineQ: preparing automatic processor");p->prepareToPlay(48000.,257);
 logMessage("FineQ: creating editor");auto editor=std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());auto* e=dynamic_cast<SynthCatEditor*>(editor.get());expect(e!=nullptr);if(!e)return;
 logMessage("FineQ: opening EQ tab");e->setEQVisible(true);logMessage("FineQ: EQ tab opened");
 auto* panel=dynamic_cast<synthcat::gui::EQPanel*>(e->findChildWithID("eq_panel"));expect(panel&&panel->isVisible());if(!panel)return;expect((p->eqProgrammeToken()&1u)!=0u);
 auto* sel=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_band_select"));auto* shape=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_shape"));auto* on=dynamic_cast<juce::ToggleButton*>(panel->findChildWithID("eq_band_enabled"));auto* hzControl=dynamic_cast<juce::Slider*>(panel->findChildWithID("eq_edit_frequency"));auto* gainControl=dynamic_cast<juce::Slider*>(panel->findChildWithID("eq_edit_gain"));auto* qControl=dynamic_cast<juce::Slider*>(panel->findChildWithID("eq_edit_q"));auto* bypass=dynamic_cast<juce::ToggleButton*>(panel->findChildWithID("eq_local_bypass"));
 expect(sel&&shape&&on&&hzControl&&gainControl&&qControl&&bypass);if(!sel||!shape||!on||!hzControl||!gainControl||!qControl||!bypass)return;
 auto* defaultFloat=dynamic_cast<juce::TextButton*>(panel->findChildWithID("eq_float_controls"));
 expect(defaultFloat&&defaultFloat->getToggleState());expect(panel->floatingControlsActive());
 // Exercise the existing docked controls independently of the new default.
 panel->setFloatingControls(false);
 logMessage("FineQ: editing band controls");
 sel->setSelectedId(24,juce::sendNotificationSync);shape->setSelectedId(2,juce::sendNotificationSync);on->setToggleState(true,juce::sendNotificationSync);hzControl->setValue(1200.,juce::sendNotificationSync);gainControl->setValue(-12.,juce::sendNotificationSync);qControl->setValue(1.5,juce::sendNotificationSync);bypass->setToggleState(false,juce::sendNotificationSync);
 auto raw=[&](unsigned i,unsigned f){return p->apvts.getRawParameterValue(bandParameterId(i,f))->load();};
 expectEquals(raw(23,enabled),1.f);expectEquals(raw(23,synthcat::eq::shape),1.f);expectWithinAbsoluteError(raw(23,hz),1200.f,.01f);expectWithinAbsoluteError(raw(23,gain),-12.f,.01f);expectWithinAbsoluteError(raw(23,q),1.5f,.001f);expectEquals(raw(0,enabled),0.f);expectEquals(p->apvts.getRawParameterValue(hostBypassId)->load(),0.f);
 begin("Advanced inspector routes edits to independent band and spectral indices");
 // A previously empty slot is not a graph node until configured. Select the occupied node explicitly.
 panel->selectGraphNode(23,synthcat::gui::fineq::Action::select);
 expect(panel->selectedGraphBands()[23]);
 auto* inspector=panel->findChildWithID("eq_inspector");expect(inspector!=nullptr);if(!inspector)return;
 auto* advanced=dynamic_cast<juce::TextButton*>(panel->findChildWithID("eq_advanced_toggle"));expect(advanced!=nullptr);if(!advanced)return;
 expect(!inspector->isVisible());const auto closedGraph=panel->graphBounds();
 advanced->setToggleState(true,juce::sendNotificationSync);
 expect(inspector->isVisible()&&advanced->getToggleState());expect(panel->graphBounds().getWidth()<closedGraph.getWidth());
 auto* page=dynamic_cast<juce::ComboBox*>(inspector->findChildWithID("eq_inspector_page"));auto* region=dynamic_cast<juce::ComboBox*>(inspector->findChildWithID("eq_region_select"));auto* view=dynamic_cast<juce::Viewport*>(inspector->findChildWithID("eq_inspector_view"));expect(page&&region&&view);if(!page||!region||!view)return;
 auto* body=view->getViewedComponent();expect(body!=nullptr);if(!body)return;
 expectEquals(page->getSelectedId(),5);
 const auto visibleRow=[&](const char* id){auto* c=body->findChildWithID(id);return c&&c->isVisible()&&!c->getBounds().isEmpty();};
 expect(visibleRow("eq_adv_placement")&&visibleRow("eq_adv_shelf_slope")&&visibleRow("eq_adv_dynamic"));
 expect(!visibleRow("eq_adv_order")&&!visibleRow("eq_adv_threshold"));
 auto editSlider=[&](const char* id,double v){auto* s=dynamic_cast<juce::Slider*>(body->findChildWithID(id));expect(s&&s->isVisible());if(s)s->setValue(v,juce::sendNotificationSync);};
 auto editChoice=[&](const char* id,int v){auto* c=dynamic_cast<juce::ComboBox*>(body->findChildWithID(id));expect(c&&c->isVisible());if(c)c->setSelectedId(v,juce::sendNotificationSync);};
 auto editToggle=[&](const char* id,bool v){auto* t=dynamic_cast<juce::ToggleButton*>(body->findChildWithID(id));expect(t&&t->isVisible());if(t)t->setToggleState(v,juce::sendNotificationSync);};
 page->setSelectedId(1,juce::sendNotificationSync);editChoice("eq_adv_placement",2);editSlider("eq_adv_shelf_slope",.5);editSlider("eq_adv_order",3.5);
 expectEquals(raw(23,placement),1.f);expectWithinAbsoluteError(raw(23,shelf),.5f,.001f);expectEquals(raw(23,order),3.5f);expectEquals(raw(0,placement),0.f);
 page->setSelectedId(2,juce::sendNotificationSync);editToggle("eq_adv_dynamic",true);editChoice("eq_adv_source",3);editChoice("eq_adv_detector",2);editSlider("eq_adv_threshold",-35);editSlider("eq_adv_ratio",5);editSlider("eq_adv_range",-12);editToggle("eq_adv_auto_threshold",true);
 expectEquals(raw(23,dynamic),1.f);expectEquals(raw(23,source),2.f);expectEquals(raw(23,detector),1.f);expectWithinAbsoluteError(raw(23,threshold),-35.f,.001f);expectWithinAbsoluteError(raw(23,ratio),5.f,.001f);expectWithinAbsoluteError(raw(23,range),-12.f,.001f);expectEquals(raw(23,autoThreshold),1.f);expectEquals(raw(0,dynamic),0.f);
 page->setSelectedId(5,juce::sendNotificationSync);expect(visibleRow("eq_adv_threshold")&&visibleRow("eq_adv_rms"));
 editChoice("eq_adv_detector",1);expect(!visibleRow("eq_adv_rms"));editChoice("eq_adv_detector",2);expect(visibleRow("eq_adv_rms"));
 page->setSelectedId(3,juce::sendNotificationSync);region->setSelectedId(12,juce::sendNotificationSync);editToggle("eq_region_enabled",true);editSlider("eq_region_high",1000);editSlider("eq_region_low",2000);editSlider("eq_region_radius",5);editSlider("eq_region_guard",20);
 auto sp=[&](unsigned i,unsigned f){return p->apvts.getRawParameterValue(spectralParameterId(i,f))->load();};
 expectEquals(sp(11,spEnabled),1.f);expectWithinAbsoluteError(sp(11,spHigh),1000.f,.01f);expectWithinAbsoluteError(sp(11,spLow),1000.f,.01f);expect(sp(11,spLow)<=sp(11,spHigh),"APVTS round-trip preserves endpoint order");editSlider("eq_region_high",500);expect(sp(11,spLow)<=sp(11,spHigh),"reverse endpoint edit preserves order");expectEquals(sp(11,spRadius),5.f);expectEquals(sp(11,spGuard),4.f);expectEquals(sp(23,spEnabled),0.f);expectEquals(sel->getSelectedId(),24);
 page->setSelectedId(4,juce::sendNotificationSync);editChoice("eq_engine_eq_linear_resolution",3);editChoice("eq_engine_eq_spectral_fft",3);editToggle("eq_engine_eq_spectral_enabled",true);
 expectEquals(p->apvts.getRawParameterValue(fixedFields[linearResolution].id)->load(),2.f);expectEquals(p->apvts.getRawParameterValue(fixedFields[spectralFFT].id)->load(),2.f);expectEquals(p->apvts.getRawParameterValue(fixedFields[spectralEnabled].id)->load(),1.f);
 // Revert costly/unsupported live request before checking the graph/screenshot.
 editToggle("eq_engine_eq_spectral_enabled",false);page->setSelectedId(2,juce::sendNotificationSync);editToggle("eq_adv_dynamic",false);page->setSelectedId(1,juce::sendNotificationSync);
 begin("Programme analyser receives real processed audio and view controls");
 auto* programmeChoice=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_spectrum_view"));auto* cutsToggle=dynamic_cast<juce::ToggleButton*>(panel->findChildWithID("eq_spectral_overlay"));expect(programmeChoice&&cutsToggle);if(!programmeChoice||!cutsToggle)return;
 juce::AudioBuffer<float> programme(2,257);juce::MidiBuffer midi;for(int b=0;b<80;++b){for(int c=0;c<2;++c)for(int i=0;i<257;++i)programme.setSample(c,i,.1f*std::sin(float(2.*3.141592653589793*1000.*(b*257+i)/48000.)));p->processBlock(programme,midi);}
 const auto spectrumDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(3);while(!panel->hasProgrammeSpectrum()&&std::chrono::steady_clock::now()<spectrumDeadline){panel->refreshNow();std::this_thread::sleep_for(std::chrono::milliseconds(2));}expect(panel->hasProgrammeSpectrum());
 begin("Analyzer visual smoothing changes only presentation");
 const auto analyzerToken=p->eqProgrammeToken();const int analyzerLatency=p->getLatencySamples();EQPresetState analyzerBefore,analyzerAfter;
 expect(captureEQPreset(p->apvts,analyzerBefore));expectEquals(programmeChoice->getSelectedId(),7);
 for(int viewId:{4,7,10,5,9,7}){programmeChoice->setSelectedId(viewId,juce::sendNotificationSync);expect(panel->hasProgrammeSpectrum());expectEquals(p->eqProgrammeToken(),analyzerToken);}
 expect(captureEQPreset(p->apvts,analyzerAfter));expectEquals(encodeEQPreset(analyzerAfter),encodeEQPreset(analyzerBefore));expectEquals(p->getLatencySamples(),analyzerLatency);
 const auto token=p->eqProgrammeToken();programmeChoice->setSelectedId(1,juce::sendNotificationSync);expect(!panel->hasProgrammeSpectrum());expect((p->eqProgrammeToken()&1u)==0u);programmeChoice->setSelectedId(4,juce::sendNotificationSync);expect((p->eqProgrammeToken()&1u)!=0u);expect(p->eqProgrammeToken()!=token);
 begin("Bounds and offscreen snapshot at supported editor sizes");
 const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!panel->hasCurrentCurve()&&std::chrono::steady_clock::now()<deadline){panel->refreshNow();std::this_thread::sleep_for(std::chrono::milliseconds(2));}expect(panel->hasCurrentCurve(),"asynchronous response curve ready");
 EQPresetState layoutBefore,layoutAfter;expect(captureEQPreset(p->apvts,layoutBefore));const int layoutLatency=p->getLatencySamples();
 for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){
    e->setSize(size.x,size.y);panel->refreshNow();
    for(auto* c:std::array<juce::Component*,7>{sel,shape,on,hzControl,gainControl,qControl,bypass})expect(!c->getBounds().isEmpty()&&panel->getLocalBounds().contains(c->getBounds()));
    expect(!inspector->getBounds().isEmpty()&&panel->getLocalBounds().contains(inspector->getBounds()));
    for(int pg=1;pg<=4;++pg){page->setSelectedId(pg,juce::sendNotificationSync);expect(!view->getBounds().isEmpty()&&inspector->getLocalBounds().contains(view->getBounds()));expect(body->getHeight()>0);}
    page->setSelectedId(1,juce::sendNotificationSync);
    const auto openGraph=panel->graphBounds();expect(!openGraph.intersects(inspector->getBounds().toFloat()));
    panel->setAdvancedInspectorVisible(false);const auto fullGraph=panel->graphBounds();
    expect(!inspector->isVisible()&&!advanced->getToggleState()&&inspector->getBounds().isEmpty());
    expect(fullGraph.getWidth()>openGraph.getWidth()&&fullGraph.getHeight()==openGraph.getHeight());
    expect(panel->getLocalBounds().toFloat().contains(fullGraph));
    expect(fullGraph.getWidth()>=panel->getWidth()-84);
    expect(!advanced->getBounds().isEmpty()&&panel->getLocalBounds().contains(advanced->getBounds()));
    expect(captureEQPreset(p->apvts,layoutAfter));expectEquals(encodeEQPreset(layoutAfter),encodeEQPreset(layoutBefore));expectEquals(p->getLatencySamples(),layoutLatency);
    auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);expectEquals(im.getWidth(),size.x);expectEquals(im.getHeight(),size.y);
    if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){juce::File f{juce::String(dir)};f.createDirectory();auto target=f.getChildFile("editor_eq_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");target.deleteFile();if(auto out=target.createOutputStream())juce::PNGImageFormat().writeImageToStream(im,*out);}
    // Floating view reuses the same controls and must not edit the sound.
    auto* floatButton=dynamic_cast<juce::TextButton*>(panel->findChildWithID("eq_float_controls"));auto* island=panel->findChildWithID("eq_band_island");
    expect(floatButton&&island);if(!floatButton||!island)return;
    panel->selectGraphNode(23,synthcat::gui::fineq::Action::select);
    panel->setFloatingControls(true);panel->resetFloatingPosition();expect(floatButton->getToggleState()&&panel->floatingControlsActive()&&island->isVisible());
    expect(!panel->floatingPositionPinned());panel->clearGraphSelection();expect(!island->isVisible()&&!hzControl->isVisible());
    panel->selectGraphNode(23,synthcat::gui::fineq::Action::select);expect(island->isVisible()&&hzControl->isVisible());
    expect(panel->graphBounds().getHeight()>fullGraph.getHeight());expect(panel->graphBounds().contains(island->getBounds().toFloat()));
    expect(hzControl->getSliderStyle()==juce::Slider::RotaryHorizontalVerticalDrag);expectEquals(hzControl->getHeight(),synthcat::gui::fineq::islandHeight-67);expectEquals(qControl->getHeight(),synthcat::gui::fineq::islandHeight-67);expect(hzControl->findColour(juce::Slider::rotarySliderFillColourId)==qControl->findColour(juce::Slider::rotarySliderFillColourId));
    expect(panel->moveFloatingControls(-10000,-10000));const auto corner=island->getPosition();
    expect(panel->moveFloatingControls(10000,10000));expect(island->getPosition()!=corner);expect(panel->graphBounds().contains(island->getBounds().toFloat()));
    const auto pinned=island->getPosition();expect(panel->floatingPositionPinned());panel->clearGraphSelection();
    panel->selectGraphNode(23,synthcat::gui::fineq::Action::select);expect(island->getPosition()==pinned&&panel->floatingPositionPinned());
    panel->resetFloatingPosition();expect(!panel->floatingPositionPinned());expect(island->isVisible());
    for(auto* c:std::array<juce::Component*,6>{sel,shape,on,hzControl,gainControl,qControl})expect(island->getBounds().contains(c->getBounds()));
    expect(captureEQPreset(p->apvts,layoutAfter));expectEquals(encodeEQPreset(layoutAfter),encodeEQPreset(layoutBefore));expectEquals(p->getLatencySamples(),layoutLatency);
    if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){auto floatingImage=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);juce::File f{juce::String(dir)};f.createDirectory();auto target=f.getChildFile("editor_eq_floating_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");target.deleteFile();if(auto out=target.createOutputStream())juce::PNGImageFormat().writeImageToStream(floatingImage,*out);}
    panel->setAdvancedInspectorVisible(true);expect(inspector->isVisible()&&advanced->getToggleState());
    if(panel->floatingControlsActive())expect(!island->getBounds().intersects(inspector->getBounds()));else expect(!island->isVisible());
    panel->setFloatingControls(false);expect(!floatButton->getToggleState()&&!island->isVisible());expect(panel->graphBounds()==openGraph);expect(hzControl->getSliderStyle()==juce::Slider::LinearHorizontal);
 }
 begin("Instance Manager is scoped, view-only and fits supported editor sizes");
 {
    using R=synthcat::dsp::InstanceSpectrumRegistry;
    using V=synthcat::gui::FineQInstancePanel;
    auto* manager=dynamic_cast<V*>(panel->findChildWithID("eq_instance_panel"));
    auto* button=dynamic_cast<juce::TextButton*>(panel->findChildWithID("eq_instance_toggle"));
    expect(manager&&button);if(manager&&button){
        EQPresetState before,after;expect(captureEQPreset(p->apvts,before));const int latency=p->getLatencySamples();
        expect(p->requestedInstanceGroup()==0&&!manager->isVisible());
        panel->setInstanceVisible(true);expect(manager->isVisible()&&button->getToggleState());
        auto* group=dynamic_cast<juce::ComboBox*>(manager->findChildWithID("eq_instance_group"));
        expect(group!=nullptr);
        for(auto size:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){
            e->setSize(size.x,size.y);
            expect(panel->getLocalBounds().contains(manager->getBounds())&&!manager->getBounds().isEmpty());
            expect(panel->getLocalBounds().contains(button->getBounds())&&!button->getBounds().intersects(manager->getBounds()));
            for(const auto* id:{"eq_instance_group","eq_instance_peer","eq_instance_overlay","eq_instance_collisions","eq_instance_close"}){
                const auto* c=manager->findChildWithID(id);expect(c&&c->isVisible()&&!c->getBounds().isEmpty()&&manager->getLocalBounds().contains(c->getBounds()),juce::String(id));
            }
            auto im=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
            expectEquals(im.getWidth(),size.x);expectEquals(im.getHeight(),size.y);
            if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){juce::File f{juce::String(dir)};f.createDirectory();auto target=f.getChildFile("editor_instances_"+juce::String(size.x)+"x"+juce::String(size.y)+".png");target.deleteFile();if(auto out=target.createOutputStream())juce::PNGImageFormat().writeImageToStream(im,*out);}
        }
        auto lease=synthcat::dsp::instanceSpectrumRegistry().join(201);
        auto other=synthcat::dsp::instanceSpectrumRegistry().join(202);
        expect(bool(lease)&&bool(other));
        if(group)group->setSelectedId(202,juce::sendNotificationSync);else manager->setGroup(201);
        expectEquals(p->requestedInstanceGroup(),201u);
        const auto until=R::Clock::now()+std::chrono::seconds(5);
        while(R::Clock::now()<until){manager->poll(true);if(manager->viewModel().membership().member)break;std::this_thread::sleep_for(std::chrono::milliseconds(2));}
        expect(manager->viewModel().membership().member&&manager->viewModel().membership().peers.count==1);
        expect(!manager->selectPeer(other.id()));
        R::Spectrum spectrum;spectrum.sampleRate=48000.;spectrum.fftSize=4096;spectrum.db.fill(-20.f);
        expect(lease.publish(lease.beginStream(),1,spectrum,R::Clock::now()));
        expect(manager->selectPeer(lease.id()));expect(manager->viewModel().remoteSpectrum().fresh);
        manager->setOverlay(true);expect(manager->overlayActive());
        panel->setInstanceVisible(false);expect(!manager->isVisible()&&!button->getToggleState());expectEquals(p->requestedInstanceGroup(),201u);
        panel->setInstanceVisible(true);expectEquals(manager->viewModel().selection(),lease.id());
        panel->setMatchVisible(true);expect(!manager->isVisible());panel->setMatchVisible(false);
        panel->setInstanceVisible(true);expect(manager->setGroup(202));expect(manager->viewModel().selection()==0);
        expect(!manager->selectPeer(lease.id()));expect(manager->setGroup(0));expect(!manager->overlayActive());
        manager->setOverlay(false);panel->setInstanceVisible(false);
        expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(before),encodeEQPreset(after));expectEquals(p->getLatencySamples(),latency);
    }
 }
 begin("FineQ contextual creation writes only the selected free slot");
 using synthcat::gui::fineq::Mode;
 EQPresetState before,after;expect(captureEQPreset(p->apvts,before));const int latency=p->getLatencySamples();
 expect(panel->createBandAt(.5,.4,Mode::stationary));expect(captureEQPreset(p->apvts,after));
 expectEquals(sel->getSelectedId(),1);expectEquals(raw(0,enabled),1.f);expectEquals(raw(0,synthcat::eq::shape),0.f);expectWithinAbsoluteError(raw(0,gain),6.f,.001f);
 expect(after.controls.spectral==before.controls.spectral&&after.controls.global==before.controls.global&&after.bypass==before.bypass&&after.controls.base.phase==before.controls.base.phase);
 for(unsigned i=1;i<slotCount;++i)expect(after.controls.base.bands[i]==before.controls.base.bands[i]);
 // Undo/redo must restore exact parameter snapshots, not only graph geometry.
 e->refreshHistoryButtons();
 auto* undoButton=dynamic_cast<juce::TextButton*>(e->findChildWithID("mar_undo"));
 auto* redoButton=dynamic_cast<juce::TextButton*>(e->findChildWithID("mar_redo"));
 expect(undoButton&&redoButton);if(undoButton&&redoButton){expect(undoButton->isEnabled());expect(!redoButton->isEnabled());}
 EQPresetState historyState;
 expect(panel->undoEdit());expect(captureEQPreset(p->apvts,historyState));expectEquals(encodeEQPreset(historyState),encodeEQPreset(before));
 e->refreshHistoryButtons();if(undoButton&&redoButton)expect(redoButton->isEnabled());
 expect(panel->redoEdit());expect(captureEQPreset(p->apvts,historyState));expectEquals(encodeEQPreset(historyState),encodeEQPreset(after));
 // A disabled, non-default slot is not free.
 auto* used=p->apvts.getParameter(bandParameterId(1,gain));used->setValueNotifyingHost(used->convertTo0to1(2.f));
 expect(captureEQPreset(p->apvts,before));expect(panel->createBandAt(.95,.6,Mode::dynamic));expect(captureEQPreset(p->apvts,after));
 expectEquals(sel->getSelectedId(),3);expectEquals(raw(2,enabled),1.f);expectEquals(raw(2,dynamic),1.f);expectEquals(raw(2,synthcat::eq::shape),2.f);
 for(unsigned i=0;i<slotCount;++i)if(i!=2)expect(after.controls.base.bands[i]==before.controls.base.bands[i]);
 expect(after.controls.spectral==before.controls.spectral&&after.controls.global==before.controls.global&&after.bypass==before.bypass);
 expect(!panel->createBandAt(.5,.5,Mode::spectral)); // minimum reserve cannot activate the stage
 expect(!panel->createBandAt(-1.,.5,Mode::stationary));
 EQPresetState unchanged;expect(captureEQPreset(p->apvts,unchanged));expectEquals(encodeEQPreset(unchanged),encodeEQPreset(after));
 expect(p->applyEQPreset(before,&before).failed());expect(captureEQPreset(p->apvts,unchanged));expectEquals(encodeEQPreset(unchanged),encodeEQPreset(after));
 expectEquals(p->getLatencySamples(),latency);
 begin("FineQ dynamic range curve follows configured depth without editing other state");
 const auto waitDynamic=[&]{const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);while(!panel->dynamicRangeCurve(2)&&std::chrono::steady_clock::now()<until){panel->refreshNow();std::this_thread::sleep_for(std::chrono::milliseconds(2));}return panel->dynamicRangeCurve(2);};
 const auto* originalEndpoint=waitDynamic();expect(originalEndpoint!=nullptr);if(!originalEndpoint)return;const auto initialEndpoint=*originalEndpoint;
 expect(panel->dynamicRangeCurve(0)==nullptr);expect(captureEQPreset(p->apvts,before));
 auto* rangeParam=p->apvts.getParameter(bandParameterId(2,range));expect(rangeParam!=nullptr);if(!rangeParam)return;
 rangeParam->setValueNotifyingHost(rangeParam->convertTo0to1(-12.f));panel->refreshNow();
 const auto* deeperEndpoint=waitDynamic();expect(deeperEndpoint&&*deeperEndpoint!=initialEndpoint);
 expect(captureEQPreset(p->apvts,after));auto dynamicOnlyRange=after;dynamicOnlyRange.controls.base.bands[2][range]=before.controls.base.bands[2][range];expectEquals(encodeEQPreset(dynamicOnlyRange),encodeEQPreset(before));
 rangeParam->setValueNotifyingHost(rangeParam->convertTo0to1(before.controls.base.bands[2][range]));panel->refreshNow();
 const auto* restoredEndpoint=waitDynamic();expect(restoredEndpoint&&*restoredEndpoint==initialEndpoint);expectEquals(p->getLatencySamples(),latency);
 begin("FineQ graph selection and transactional group wheel editing");
 using synthcat::gui::fineq::Action;
 panel->selectGraphNode(0,Action::select);panel->selectGraphNode(2,Action::toggleSelection);
 expect(panel->selectedGraphBands().count()==2&&panel->selectedGraphBands()[0]&&panel->selectedGraphBands()[2]);
 expect(captureEQPreset(p->apvts,before));expect(panel->adjustGraphWheel(0,1.,{}));expect(captureEQPreset(p->apvts,after));
 expect(after.controls.base.bands[0][q]>before.controls.base.bands[0][q]);expect(after.controls.base.bands[2][q]>before.controls.base.bands[2][q]);
 for(unsigned i=0;i<slotCount;++i)if(i!=0&&i!=2)expect(after.controls.base.bands[i]==before.controls.base.bands[i]);
 expect(after.controls.spectral==before.controls.spectral&&after.controls.global==before.controls.global&&after.bypass==before.bypass);
 expect(!panel->adjustGraphWheel(0,1.,{false,true,false}));expect(captureEQPreset(p->apvts,unchanged));expectEquals(encodeEQPreset(unchanged),encodeEQPreset(after));
 panel->selectGraphNode(0,Action::select);panel->selectGraphNode(2,Action::rangeSelection);expect(panel->selectedGraphBands()[0]&&panel->selectedGraphBands()[2]);
 expectEquals(p->getLatencySamples(),latency);
 begin("FineQ relative group dragging, axis restrictions and stale state protection");
 panel->selectGraphNode(0,Action::select);panel->selectGraphNode(2,Action::toggleSelection);
 struct HostGestureProbe final:juce::AudioProcessorParameter::Listener{
    juce::RangedAudioParameter* parameter;
    std::atomic<int> starts{0},ends{0},values{0};
    explicit HostGestureProbe(juce::RangedAudioParameter* p):parameter(p){if(parameter)parameter->addListener(this);}
    ~HostGestureProbe()override{if(parameter)parameter->removeListener(this);}
    void parameterGestureChanged(int,bool starting)override{if(starting)++starts;else ++ends;}
    void parameterValueChanged(int,float)override{++values;}
 };
 expect(captureEQPreset(p->apvts,before));
 {
    HostGestureProbe probe(p->apvts.getParameter(bandParameterId(0,gain)));
    expect(probe.parameter&&probe.parameter->isAutomatable());
    expect(panel->beginGroupDrag(0,{}));expect(panel->updateGroupDrag(-.015,.025,true));
    expect(probe.starts.load()==1&&probe.ends.load()==0&&probe.values.load()>=1);
    expect(panel->updateGroupDrag(-.025,.05,true));
    expect(probe.starts.load()==1&&probe.ends.load()==0&&probe.values.load()>=2);
    panel->finishGroupDrag();expect(probe.starts.load()==1&&probe.ends.load()==1);
 }
 expect(captureEQPreset(p->apvts,after));
 const double r0=double(after.controls.base.bands[0][hz])/before.controls.base.bands[0][hz],r2=double(after.controls.base.bands[2][hz])/before.controls.base.bands[2][hz];
 expect(r0<1.);expectWithinAbsoluteError(r0,r2,1.e-5);expectWithinAbsoluteError(after.controls.base.bands[0][gain]-before.controls.base.bands[0][gain],-3.f,.11f);expectWithinAbsoluteError(after.controls.base.bands[2][gain]-before.controls.base.bands[2][gain],-3.f,.11f);
 for(unsigned i=0;i<slotCount;++i)if(i!=0&&i!=2)expect(after.controls.base.bands[i]==before.controls.base.bands[i]);
 expect(after.controls.spectral==before.controls.spectral&&after.controls.global==before.controls.global&&after.bypass==before.bypass);
 expect(panel->undoEdit());expect(captureEQPreset(p->apvts,historyState));expectEquals(encodeEQPreset(historyState),encodeEQPreset(before));
 expect(panel->redoEdit());expect(captureEQPreset(p->apvts,historyState));expectEquals(encodeEQPreset(historyState),encodeEQPreset(after));
 before=after;expect(panel->beginGroupDrag(0,{true,false,true}));expect(panel->updateGroupDrag(.2,-.1,true));panel->finishGroupDrag();expect(captureEQPreset(p->apvts,after));
 expectEquals(after.controls.base.bands[0][hz],before.controls.base.bands[0][hz]);expectEquals(after.controls.base.bands[0][gain],before.controls.base.bands[0][gain]);expect(after.controls.base.bands[0][q]>before.controls.base.bands[0][q]);
 expect(panel->beginGroupDrag(0,{}));used->setValueNotifyingHost(used->convertTo0to1(3.f));expect(captureEQPreset(p->apvts,before));expect(!panel->updateGroupDrag(.02,.01,true));panel->finishGroupDrag();expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
 expect(!panel->undoEdit());expect(captureEQPreset(p->apvts,historyState));expectEquals(encodeEQPreset(historyState),encodeEQPreset(after));
 expectEquals(p->getLatencySamples(),latency);
 begin("FineQ frequency viewport is view-only and creation follows the zoomed axis");
 expect(captureEQPreset(p->apvts,before));
 const double centre=panel->frequencyAtView(.5);
 expect(panel->zoomFrequencyView(.5,4.));expectWithinAbsoluteError(panel->frequencyViewport().span(),.25,1.e-12);
 expectWithinAbsoluteError(panel->frequencyAtView(.5),centre,1.e-8);
 expect(panel->panFrequencyView(-.1));expect(panel->frequencyAtView(.5)>centre);
 expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
 const double zoomHz=panel->frequencyAtView(.5);
 expect(panel->createBandAt(.5,.4,Mode::stationary));expect(captureEQPreset(p->apvts,after));
 const unsigned created=unsigned(sel->getSelectedId()-1);expect(created<slotCount);if(created<slotCount)expectWithinAbsoluteError(double(raw(created,hz)),zoomHz,.02);
 expect(after.controls.spectral==before.controls.spectral&&after.controls.global==before.controls.global&&after.bypass==before.bypass);
 before=after;panel->resetFrequencyView();expectEquals(panel->frequencyViewport().span(),1.);expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));expectEquals(p->getLatencySamples(),latency);
 begin("Selectable vertical range is view-only and uses consistent creation and drag gain");
 auto* vertical=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_vertical_range"));
 expect(vertical&&vertical->getSelectedId()==4);if(!vertical)return;
 expect(captureEQPreset(p->apvts,before));
 for(int i=1;i<=4;++i){
    vertical->setSelectedId(i,juce::sendNotificationSync);
    const double ranges[]{3.,6.,12.,30.};expectEquals(panel->verticalRangeDb(),ranges[i-1]);
    expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));expectEquals(p->getLatencySamples(),latency);
 }
 expect(!panel->setVerticalRange(4.));expectEquals(panel->verticalRangeDb(),30.);
 expect(panel->setVerticalRange(3.));expect(panel->createBandAt(.55,.25,Mode::stationary));
 const unsigned precisionSlot=unsigned(sel->getSelectedId()-1);expect(precisionSlot<slotCount);if(precisionSlot>=slotCount)return;
 expectWithinAbsoluteError(raw(precisionSlot,gain),1.5f,.051f);
 expect(panel->beginGroupDrag(precisionSlot,{}));expect(panel->updateGroupDrag(0.,-.1,true));panel->finishGroupDrag();
 expectWithinAbsoluteError(raw(precisionSlot,gain),2.1f,.051f);
 expect(panel->setVerticalRange(30.));expectWithinAbsoluteError(raw(precisionSlot,gain),2.1f,.051f);expectEquals(p->getLatencySamples(),latency);
 begin("FineQ spectral graph creation, mode selector and range restrictions");
 p->releaseResources();
 auto* reserve=p->apvts.getParameter(hostBudgetId);expect(reserve!=nullptr);if(!reserve)return;
 reserve->setValueNotifyingHost(reserve->convertTo0to1(2.f));p->prepareToPlay(48000.,257);
 const auto spectralLatency=p->getLatencySamples();expectEquals(p->eqControlStatus(),1);
 expect(captureEQPreset(p->apvts,before));
 expect(panel->createBandAt(.65,.5,Mode::spectral));expect(captureEQPreset(p->apvts,after));
 const unsigned nodeSlot=unsigned(sel->getSelectedId()-1);expect(nodeSlot<slotCount);if(nodeSlot>=slotCount)return;
 expectEquals(after.controls.nodeModes[nodeSlot],1.f);expectEquals(raw(nodeSlot,dynamic),0.f);expectEquals(raw(nodeSlot,range),-6.f);
 expect(after.controls.spectral==before.controls.spectral&&after.controls.global==before.controls.global&&after.bypass==before.bypass);
 for(unsigned i=0;i<slotCount;++i)if(i!=nodeSlot)expect(after.controls.base.bands[i]==before.controls.base.bands[i]&&after.controls.nodeModes[i]==before.controls.nodeModes[i]);
 auto* modeChoice=dynamic_cast<juce::ComboBox*>(panel->findChildWithID("eq_band_mode"));expect(modeChoice&&modeChoice->getSelectedId()==3);if(!modeChoice)return;
 expect(panel->adjustGraphWheel(nodeSlot,-2.,{false,true,false}));expectWithinAbsoluteError(raw(nodeSlot,range),-8.f,.001f);
 page->setSelectedId(2,juce::sendNotificationSync);
 auto* ordinaryThreshold=body->findChildWithID("eq_adv_threshold");auto* spectralDepth=dynamic_cast<juce::Slider*>(body->findChildWithID("eq_adv_range"));
 expect(ordinaryThreshold&&!ordinaryThreshold->isEnabled());expect(spectralDepth&&spectralDepth->isEnabled());if(spectralDepth)spectralDepth->setValue(10.,juce::sendNotificationSync);
 expectEquals(raw(nodeSlot,range),0.f);
 page->setSelectedId(5,juce::sendNotificationSync);
 expect(!visibleRow("eq_adv_threshold")&&!visibleRow("eq_adv_placement")&&visibleRow("eq_adv_range")&&visibleRow("eq_adv_ratio"));
 expect(spectralDepth&&spectralDepth->getMaximum()==0.);
 page->setSelectedId(2,juce::sendNotificationSync);
 modeChoice->setSelectedId(1,juce::sendNotificationSync);expectEquals(p->apvts.getRawParameterValue(spectralNodeModeId(nodeSlot))->load(),0.f);
 modeChoice->setSelectedId(2,juce::sendNotificationSync);expectEquals(raw(nodeSlot,dynamic),1.f);
 modeChoice->setSelectedId(3,juce::sendNotificationSync);expectEquals(p->apvts.getRawParameterValue(spectralNodeModeId(nodeSlot))->load(),1.f);expectEquals(raw(nodeSlot,dynamic),0.f);
 expectEquals(p->getLatencySamples(),spectralLatency);
 begin("Contextual floating island exposes the selected node depth and dynamic range");
 panel->setAdvancedInspectorVisible(false);panel->selectGraphNode(nodeSlot,Action::select);panel->setFloatingControls(true);panel->resetFloatingPosition();
 auto* contextualRange=dynamic_cast<juce::Slider*>(panel->findChildWithID("eq_float_range"));
 expect(contextualRange&&contextualRange->isVisible());if(!contextualRange)return;
 expectEquals(contextualRange->getMaximum(),0.);expect(captureEQPreset(p->apvts,before));
 contextualRange->setValue(-9.,juce::sendNotificationSync);expectWithinAbsoluteError(raw(nodeSlot,range),-9.f,.001f);
 expect(captureEQPreset(p->apvts,after));auto onlyRange=after;onlyRange.controls.base.bands[nodeSlot][range]=before.controls.base.bands[nodeSlot][range];expectEquals(encodeEQPreset(onlyRange),encodeEQPreset(before));
 modeChoice->setSelectedId(1,juce::sendNotificationSync);expect(!contextualRange->isVisible());
 modeChoice->setSelectedId(2,juce::sendNotificationSync);expect(contextualRange->isVisible());expectEquals(contextualRange->getMaximum(),30.);
 modeChoice->setSelectedId(3,juce::sendNotificationSync);expect(contextualRange->isVisible());expectEquals(contextualRange->getMaximum(),0.);
 expect(captureEQPreset(p->apvts,before));
 panel->setFloatingControls(false);expect(contextualRange->isVisible()&&contextualRange->getSliderStyle()==juce::Slider::LinearHorizontal);
 expectEquals(contextualRange->getMaximum(),0.);expect(!contextualRange->getBounds().isEmpty()&&panel->getLocalBounds().contains(contextualRange->getBounds()));
 expect(panel->parameterForControl(*contextualRange)==p->apvts.getParameter(bandParameterId(nodeSlot,range)));
 expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
 modeChoice->setSelectedId(2,juce::sendNotificationSync);expect(contextualRange->isVisible());expectEquals(contextualRange->getMaximum(),30.);
 contextualRange->setValue(4.,juce::sendNotificationSync);expectWithinAbsoluteError(raw(nodeSlot,range),4.f,.001f);
 // Positive dynamic range is incompatible with attenuation-only spectral mode.
 expect(!panel->setBandMode(nodeSlot,Mode::spectral));expectEquals(raw(nodeSlot,range),4.f);
 expectEquals(p->apvts.getRawParameterValue(spectralNodeModeId(nodeSlot))->load(),0.f);
 contextualRange->setValue(-9.,juce::sendNotificationSync);expectWithinAbsoluteError(raw(nodeSlot,range),-9.f,.001f);
 modeChoice->setSelectedId(1,juce::sendNotificationSync);expect(!contextualRange->isVisible()&&contextualRange->getBounds().isEmpty());
 modeChoice->setSelectedId(3,juce::sendNotificationSync);expect(contextualRange->isVisible());expectEquals(contextualRange->getMaximum(),0.);
 contextualRange->setValue(-9.,juce::sendNotificationSync);expectWithinAbsoluteError(raw(nodeSlot,range),-9.f,.001f);
 expect(captureEQPreset(p->apvts,before));panel->setFloatingControls(true);expect(contextualRange->isVisible()&&contextualRange->getSliderStyle()==juce::Slider::RotaryHorizontalVerticalDrag);
 expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
 panel->clearGraphSelection();expect(!contextualRange->isVisible()&&!hzControl->isVisible());
 expectEquals(p->getLatencySamples(),spectralLatency);
 begin("FineQ selected spectral trace follows completed node telemetry");
 panel->selectGraphNode(nodeSlot,Action::select);panel->refreshNow();
 juce::AudioBuffer<float> spectralAudio(2,257);const auto detailDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 const auto detailHz=double(raw(nodeSlot,hz));unsigned detailClock=0;
 while((!panel->hasSelectedSpectralDetail()||!panel->hasEffectiveResponse())&&std::chrono::steady_clock::now()<detailDeadline){
    for(int i=0;i<257;++i){const float v=.2f*float(std::sin(6.283185307179586*detailHz*detailClock++/48000.));spectralAudio.setSample(0,i,v);spectralAudio.setSample(1,i,v);}
    p->processBlock(spectralAudio,midi);panel->refreshNow();
 }
 expect(panel->hasSelectedSpectralDetail());expect(panel->hasEffectiveResponse());
 const auto* targetRange=panel->selectedSpectralRange();expect(targetRange&&targetRange->valid&&targetRange->slot==nodeSlot&&targetRange->hasCut);
 if(targetRange)expectWithinAbsoluteError(targetRange->depth,9.,.001);
 if(panel->hasSelectedSpectralDetail()&&panel->hasEffectiveResponse()){
    if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){
        auto spectralImage=e->createComponentSnapshot(e->getLocalBounds(),true,1.f);
        juce::File f{juce::String(dir)};f.createDirectory();auto target=f.getChildFile("editor_eq_spectral_selected.png");
        target.deleteFile();if(auto out=target.createOutputStream())juce::PNGImageFormat().writeImageToStream(spectralImage,*out);
    }
    expect(captureEQPreset(p->apvts,before));
    expect(panel->setVerticalRange(6.));expect(panel->hasEffectiveResponse());expect(panel->setVerticalRange(30.));
    cutsToggle->setToggleState(false,juce::sendNotificationSync);expect(!panel->hasSelectedSpectralDetail());expect(panel->selectedSpectralRange()!=nullptr);
    cutsToggle->setToggleState(true,juce::sendNotificationSync);
    expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
 }
 panel->clearGraphSelection();expect(!panel->hasSelectedSpectralDetail());expect(panel->selectedSpectralRange()==nullptr);expect(panel->hasEffectiveResponse());expectEquals(p->getLatencySamples(),spectralLatency);
 begin("Floating island hides irrelevant gain for cut filters without erasing it");
 panel->selectGraphNode(0,Action::select);const auto storedGain=raw(0,gain);
 shape->setSelectedId(4,juce::sendNotificationSync);
 expect(!gainControl->isVisible()&&gainControl->getBounds().isEmpty());expectEquals(raw(0,gain),storedGain);
 expect(hzControl->isVisible()&&qControl->isVisible());
 begin("Contextual Order knob and docked slider share the selected APVTS parameter");
 auto* orderKnob=dynamic_cast<juce::Slider*>(panel->findChildWithID("eq_edit_order"));
 expect(orderKnob&&orderKnob->isVisible());if(!orderKnob)return;
 const auto originalOrder=raw(0,order);
 for(bool floating:{true,false}){
     panel->setFloatingControls(floating);expect(orderKnob->isVisible()&&!orderKnob->getBounds().isEmpty());
     expect(orderKnob->getSliderStyle()==(floating?juce::Slider::RotaryHorizontalVerticalDrag:juce::Slider::LinearHorizontal));
     expect(panel->parameterForControl(*orderKnob)==p->apvts.getParameter(bandParameterId(0,order)));
     expect(!gainControl->isVisible()&&gainControl->getBounds().isEmpty());
     expect(!orderKnob->getBounds().intersects(qControl->getBounds()));
     orderKnob->setValue(3.5,juce::sendNotificationSync);expectEquals(raw(0,order),3.5f);
     shape->setSelectedId(6,juce::sendNotificationSync);expect(orderKnob->isVisible());expectEquals(orderKnob->getInterval(),2.);
     orderKnob->setValue(5.,juce::sendNotificationSync);expectEquals(raw(0,order),6.f);
     shape->setSelectedId(4,juce::sendNotificationSync);expectEquals(orderKnob->getInterval(),.5);
     orderKnob->setValue(originalOrder,juce::sendNotificationSync);expectEquals(raw(0,order),originalOrder);
 }
 panel->setFloatingControls(true);
 shape->setSelectedId(1,juce::sendNotificationSync);expect(gainControl->isVisible());expect(!orderKnob->isVisible()&&orderKnob->getBounds().isEmpty());expectEquals(raw(0,gain),storedGain);
 expectEquals(p->getLatencySamples(),spectralLatency);
 begin("FineQ render cache and profiler stress: full stationary bank");
 EQPresetState stress;expect(captureEQPreset(p->apvts,stress));
 stress.controls.base.phase=0.f;
 for(unsigned i=0;i<slotCount;++i){
    auto& b=stress.controls.base.bands[i];b[enabled]=1.f;b[synthcat::eq::shape]=0.f;
    b[hz]=float(30.*std::pow(500.,double(i)/(slotCount-1)));b[gain]=i%2?3.f:-3.f;b[q]=1.f;b[dynamic]=0.f;
    stress.controls.nodeModes[i]=0.f;stress.controls.spectral[i][spEnabled]=0.f;
 }
 stress.bypass=0.f;
 const auto loaded=p->applyEQPreset(stress);expect(loaded.wasOk(),loaded.getErrorMessage());
 if(loaded.wasOk()){
    panel->resetFrequencyView();panel->setVerticalRange(30.);panel->refreshNow();
    const auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while(!panel->hasCurrentCurve()&&std::chrono::steady_clock::now()<until){panel->refreshNow();std::this_thread::sleep_for(std::chrono::milliseconds(2));}
    expect(panel->hasCurrentCurve());
    panel->enableRenderProfiling(true);
    for(int i=0;i<12;++i){panel->refreshNow();auto image=panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f);expect(image.isValid());}
    auto metrics=panel->renderStatistics();
    expect(metrics.paint.count>=12&&metrics.refresh.count>=12);
    expect(metrics.gridHits>0&&metrics.pathHits>0);
    const auto misses=metrics.gridMisses;
    expect(metrics.curveHits>0,"stationary response path reused");
    expect(captureEQPreset(p->apvts,before));
    for(double db:{3.,6.,12.,30.}){
        expect(panel->setVerticalRange(db));expect(panel->zoomFrequencyView(.5,2.));
        auto image=panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f);expect(image.isValid());
        panel->resetFrequencyView();
    }
    expect(panel->renderStatistics().gridMisses>misses);
    expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
    metrics=panel->renderStatistics();
    logMessage("FineQ offscreen paint mean/P95/P99 ms: "+juce::String(metrics.paint.meanMs,3)+" / "+juce::String(metrics.paint.p95Ms,3)+" / "+juce::String(metrics.paint.p99Ms,3));
    logMessage("FineQ refresh mean ms: "+juce::String(metrics.refresh.meanMs,3));
    panel->enableRenderProfiling(false);expect(panel->renderStatistics().paint.count==0);
    // Keep the original mixed zoom benchmark above. Also measure a longer
    // warmed stationary run separately, without zoom or telemetry refresh.
    panel->resetFrequencyView();panel->setVerticalRange(30.);
    auto warmImage=panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f);
    expect(warmImage.isValid());
    panel->enableRenderProfiling(true);
    for(int frame=0;frame<120;++frame)
        expect(panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f).isValid());
    const auto steady=panel->renderStatistics();
    expect(steady.paint.count==120&&steady.curveHits>=120&&steady.curveMisses==0);
    logMessage("FineQ warmed stationary paint mean/P95/P99/max ms: "+juce::String(steady.paint.meanMs,3)+" / "+juce::String(steady.paint.p95Ms,3)+" / "+juce::String(steady.paint.p99Ms,3)+" / "+juce::String(steady.paint.maxMs,3));
    panel->enableRenderProfiling(false);
 }
 begin("FineQ mixed 24-band native stress with live programme and effective response");
 // Independent fixture: earlier inspector tests intentionally leave routing
 // and adaptive settings that are incompatible with spectral node mode.
 EQPresetState mixed;
 mixed.controls.global[spectralFFT]=3.f;
 mixed.controls.global[spectralOverlap]=1.f;
 for(unsigned i=0;i<slotCount;++i){
    auto& b=mixed.controls.base.bands[i];b[enabled]=1.f;
    b[hz]=float(40.*std::pow(300.,double(i)/(slotCount-1)));b[q]=1.f;b[gain]=i%2?3.f:-3.f;
    b[dynamic]=i%3==1?1.f:0.f;b[range]=-6.f;b[attack]=10.f+i;
    mixed.controls.nodeModes[i]=i%3==2?1.f:0.f;
 }
 unsigned mixedRequired=0;expect(validateEQPreset(mixed,48000.,2,mixedRequired));
 const auto mixedLoaded=p->applyEQPreset(mixed);expect(mixedLoaded.wasOk(),mixedLoaded.getErrorMessage());
 if(mixedLoaded.wasOk()){
    programmeChoice->setSelectedId(7,juce::sendNotificationSync);
    cutsToggle->setToggleState(true,juce::sendNotificationSync);
    panel->resetFrequencyView();panel->setVerticalRange(30.);panel->refreshNow();
    panel->selectGraphNode(2,Action::select);panel->refreshNow();
    unsigned mixedClock=0;juce::AudioBuffer<float> mixedAudio(2,257);
    const auto feedMixed=[&]{
        bool finite=true;
        for(int block=0;block<6;++block){
            for(int i=0;i<257;++i){const double t=double(mixedClock++)/48000.;
                mixedAudio.setSample(0,i,float(.2*std::sin(6.283185307179586*750*t)+.1*std::sin(6.283185307179586*6000*t)));
                mixedAudio.setSample(1,i,float(.2*std::cos(6.283185307179586*900*t)));}
            p->processBlock(mixedAudio,midi);
            for(int c=0;c<2;++c)for(int i=0;i<257;++i)finite&=std::isfinite(mixedAudio.getSample(c,i));
        }
        expect(finite);panel->refreshNow();
    };
    const auto ready=[&]{return panel->hasCurrentCurve()&&panel->hasEffectiveResponse()&&panel->hasSelectedSpectralDetail()&&panel->hasProgrammeSpectrum();};
    const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(8);
    while(!ready()&&std::chrono::steady_clock::now()<limit){feedMixed();std::this_thread::sleep_for(std::chrono::milliseconds(2));}
    expect(ready(),"mixed preview and programme ready");
    if(ready()){
        expect(captureEQPreset(p->apvts,before));
        panel->enableRenderProfiling(true);
        unsigned effectiveFrames=0,spectralFrames=0,programmeFrames=0;
        for(int frame=0;frame<120;++frame){
            feedMixed();
            if(frame==40)expect(panel->zoomFrequencyView(.5,2.));
            if(frame==80){panel->resetFrequencyView();expect(panel->setVerticalRange(12.));}
            auto image=panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f);expect(image.isValid());
            if(panel->hasEffectiveResponse())++effectiveFrames;
            if(panel->hasSelectedSpectralDetail())++spectralFrames;
            if(panel->hasProgrammeSpectrum())++programmeFrames;
        }
        const auto m=panel->renderStatistics();expect(m.paint.count>=120&&m.refresh.count>=120);
        expect(m.pathHits>0&&m.gridHits>0&&m.gridMisses>=2);
        expect(effectiveFrames>0,"effective response observed during mixed stress");
        expect(spectralFrames>0&&programmeFrames>0,"spectral detail and programme observed during mixed stress");
        logMessage("FineQ mixed frames with effective/spectral/programme: "+juce::String(effectiveFrames)+" / "+juce::String(spectralFrames)+" / "+juce::String(programmeFrames)+" of 120");
        logMessage("FineQ mixed paint over 16.67 ms: "+juce::String(static_cast<int>(m.paint.overBudget))+" / "+juce::String(static_cast<int>(m.paint.count)));
        expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
        expectEquals(p->getLatencySamples(),spectralLatency);
        logMessage("FineQ mixed offscreen paint mean/P95/P99/max ms: "+juce::String(m.paint.meanMs,3)+" / "+juce::String(m.paint.p95Ms,3)+" / "+juce::String(m.paint.p99Ms,3)+" / "+juce::String(m.paint.maxMs,3));
        logMessage("FineQ mixed refresh mean ms: "+juce::String(m.refresh.meanMs,3));
        logMessage("FineQ mixed mean per draw call band/spectral/effective/spectrum ms: "+juce::String(m.bandDraw.meanMs,3)+" / "+juce::String(m.spectralDraw.meanMs,3)+" / "+juce::String(m.effectiveDraw.meanMs,3)+" / "+juce::String(m.spectrumDraw.meanMs,3));
        logMessage("FineQ mixed spectral cache hit/miss: "+juce::String(static_cast<juce::uint64>(m.spectralHits))+" / "+juce::String(static_cast<juce::uint64>(m.spectralMisses)));
        logMessage("FineQ mixed effective cache hit/miss: "+juce::String(static_cast<juce::uint64>(m.effectiveHits))+" / "+juce::String(static_cast<juce::uint64>(m.effectiveMisses)));
        expect(m.spectralDraw.count>0&&m.effectiveDraw.count>0&&m.bandDraw.count>0&&m.spectrumDraw.count>0);
        const char* phaseNames[]{"header/grid","programme","curves","nodes/overlays","labels"};
        for(unsigned phase=0;phase<synthcat::gui::fineq::paintPhaseCount;++phase){
            const auto& timing=m.phases[phase];
            expect(timing.count==m.paint.count);
            logMessage("FineQ mixed phase "+juce::String(phaseNames[phase])+" mean/P95 ms: "+juce::String(timing.meanMs,3)+" / "+juce::String(timing.p95Ms,3));
        }
        logMessage("FineQ mixed ordinary curve cache hit/miss: "+juce::String(static_cast<juce::uint64>(m.curveHits))+" / "+juce::String(static_cast<juce::uint64>(m.curveMisses)));
        logMessage("FineQ mixed node shape/text per call mean/P95 ms: "+juce::String(m.nodeShapeDraw.meanMs,3)+" / "+juce::String(m.nodeShapeDraw.p95Ms,3)+" ; "+juce::String(m.nodeTextDraw.meanMs,3)+" / "+juce::String(m.nodeTextDraw.p95Ms,3));
        logMessage("FineQ mixed node geometry hit/miss: "+juce::String(static_cast<juce::uint64>(m.nodeGeometryHits))+" / "+juce::String(static_cast<juce::uint64>(m.nodeGeometryMisses)));
        logMessage("FineQ mixed text layout hit/miss: "+juce::String(static_cast<juce::uint64>(m.textHits))+" / "+juce::String(static_cast<juce::uint64>(m.textMisses)));
        expect(m.nodeShapeDraw.count>0&&m.nodeTextDraw.count>0&&m.nodeGeometryHits>0&&m.textHits>0);
        panel->enableRenderProfiling(false);
        // Freeze the accepted display state, without advancing samples or
        // consuming another worker frame between the two paints.
        const auto cachedLimit=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        while(!ready()&&std::chrono::steady_clock::now()<cachedLimit){feedMixed();std::this_thread::sleep_for(std::chrono::milliseconds(2));}
        expect(ready(),"cached paint fixture ready");
        if(ready()){
            panel->enableRenderProfiling(true);
            expect(panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f).isValid());
            const auto first=panel->renderStatistics();
            expect(panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f).isValid());
            const auto repeated=panel->renderStatistics();
            expect(repeated.spectralHits>first.spectralHits&&repeated.spectralMisses==first.spectralMisses,"unchanged spectral paths reused");
            expect(repeated.effectiveHits>first.effectiveHits&&repeated.effectiveMisses==first.effectiveMisses,"unchanged effective paths reused");
            expect(repeated.curveHits>first.curveHits&&repeated.curveMisses==first.curveMisses,"unchanged ordinary paths reused");
            expect(repeated.nodeGeometryHits>first.nodeGeometryHits&&repeated.nodeGeometryMisses==first.nodeGeometryMisses,"unchanged node geometry reused");
            expect(panel->zoomFrequencyView(.5,2.));
            expect(panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f).isValid());
            const auto zoomed=panel->renderStatistics();
            expect(zoomed.spectralMisses>repeated.spectralMisses&&zoomed.effectiveMisses>repeated.effectiveMisses,"viewport change rebuilds both path caches");
            expect(zoomed.curveMisses>repeated.curveMisses,"viewport change rebuilds ordinary paths");
            expect(zoomed.nodeGeometryMisses>repeated.nodeGeometryMisses,"viewport change rebuilds node geometry");
            panel->enableRenderProfiling(false);panel->resetFrequencyView();
        }
        begin("FineQ controlled snapshot backend and text layout A/B");
        // Preserve the production/default path and fixture dimensions.
        const auto originalSize=e->getBounds();
        const auto originalVertical=12.;
        panel->setVerticalRange(30.);
        juce::SoftwareImageType software;
        juce::NativeImageType native;
        const auto reportContext=[&](const char* name,const juce::ImageType& type){
            juce::Image image(juce::Image::ARGB,32,32,true,type);
            expect(image.isValid());
            if(image.isValid()){
                juce::Graphics g(image);
                logMessage("FineQ A/B context "+juce::String(name)+": "+juce::String(typeid(g.getInternalContext()).name()));
            }
        };
        reportContext("software",software);reportContext("native",native);
        using synthcat::gui::fineq::TimingWindow;
        constexpr unsigned pairsPerCase=20;
        for(const auto size:{juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){
            e->setSize(size.x,size.y);panel->resetFrequencyView();panel->refreshNow();
            for(float scale:{1.f,1.25f,2.f}){
                for(bool nativeTarget:{false,true}){
                    const juce::ImageType& type=nativeTarget?static_cast<const juce::ImageType&>(native):static_cast<const juce::ImageType&>(software);
                    const auto label=juce::String(nativeTarget?"native":"software")+" editor="+juce::String(size.x)+"x"+juce::String(size.y)+" panel="+juce::String(panel->getWidth())+"x"+juce::String(panel->getHeight())+" scale="+juce::String(scale,2);
                    std::array<TimingWindow,2> wall,cpu,readback;
                    unsigned accepted=0,rejected=0;
                    // Warm both modes; do not time initial glyph/geometry setup.
                    for(bool cached:{false,true}){
                        feedMixed();
                        expect(fineqSnapshot(*panel,scale,type,cached).valid);
                    }
                    for(unsigned pair=0;pair<pairsPerCase;++pair){
                        feedMixed();
                        const auto waitLimit=std::chrono::steady_clock::now()+std::chrono::seconds(2);
                        while(!ready()&&std::chrono::steady_clock::now()<waitLimit){feedMixed();std::this_thread::sleep_for(std::chrono::milliseconds(2));}
                        if(!ready()){++rejected;continue;}
                        std::array<FineQSnapshotSample,2> samples;
                        // Counterbalance A/B order. No audio feed, refresh,
                        // resize or user input between the two snapshots.
                        const unsigned first=(pair+unsigned(nativeTarget))%2;
                        samples[first]=fineqSnapshot(*panel,scale,type,first!=0);
                        samples[1-first]=fineqSnapshot(*panel,scale,type,first==0);
                        expect(samples[0].valid&&samples[1].valid);
                        if(!ready()||!samples[0].valid||!samples[1].valid){++rejected;continue;}
                        ++accepted;
                        for(unsigned mode=0;mode<2;++mode){
                            wall[mode].add(samples[mode].wallMs);
                            readback[mode].add(samples[mode].pixelReadMs);
                            if(samples[0].cpuMs&&samples[1].cpuMs)cpu[mode].add(*samples[mode].cpuMs);
                        }
                    }
                    expect(accepted+rejected==pairsPerCase);
                    expect(accepted>0,"A/B requires at least one valid live pair");
                    logMessage("FineQ A/B "+label+" accepted/rejected: "+juce::String(accepted)+" / "+juce::String(rejected));
                    for(unsigned mode=0;mode<2;++mode){
                        const auto w=wall[mode].summary(),c=cpu[mode].summary(),r=readback[mode].summary();
                        expect(w.count==accepted&&r.count==accepted);
                        expect(c.count==cpu[1-mode].summary().count);
                        logMessage("FineQ A/B "+label+(mode?" cached":" JUCE")+" snapshot wall mean/P95/max ms: "+juce::String(w.meanMs,3)+" / "+juce::String(w.p95Ms,3)+" / "+juce::String(w.maxMs,3)+"; over 16.67 ms: "+juce::String(static_cast<int>(w.overBudget))+" / "+juce::String(static_cast<int>(w.count))+"; thread CPU mean ms: "+(c.count?juce::String(c.meanMs,3):juce::String("unavailable"))+"; CPU samples: "+juce::String(static_cast<int>(c.count))+"; pixel read mean/P95 ms: "+juce::String(r.meanMs,3)+" / "+juce::String(r.p95Ms,3));
                    }
                }
            }
        }
        panel->useCachedTextForBenchmark(true);
        e->setSize(originalSize.getWidth(),originalSize.getHeight());
        panel->setVerticalRange(originalVertical);panel->resetFrequencyView();panel->refreshNow();
        expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
        expectEquals(p->getLatencySamples(),spectralLatency);
    }
 }
 begin("FineQ live paint monitor is opt-in and does not change processor state");
 {
    const auto* perf=panel->findChildWithID("eq_performance_monitor");
    expect(perf!=nullptr);
    const auto size=e->getBounds();
    for(const auto dims:{juce::Point<int>(880,560),juce::Point<int>(1000,580),juce::Point<int>(1400,800)}){
        e->setSize(dims.x,dims.y);
        if(perf){
            expect(!perf->getBounds().isEmpty()&&panel->getLocalBounds().contains(perf->getBounds()));
            for(const auto* id:{"eq_status","eq_fineq_branding","eq_instance_toggle","eq_match_toggle"}){
                const auto* c=panel->findChildWithID(id);expect(c!=nullptr);
                if(c)expect(!perf->getBounds().intersects(c->getBounds()));
            }
        }
    }
    e->setSize(size.getWidth(),size.getHeight());
    expect(!panel->performanceCaptureStats().active);
    const auto latency=p->getLatencySamples();
    expect(captureEQPreset(p->apvts,before));
    panel->startPerformanceCapture();expect(panel->performanceCaptureStats().active);
    expect(panel->performanceCaptureStats().totalPaints==0);
    if(!panel->isShowing()){
        expect(panel->createComponentSnapshot(panel->getLocalBounds(),true,1.f).isValid());
        expect(panel->performanceCaptureStats().totalPaints==0,"unattached snapshot excluded from live capture");
    }
    expect(panel->performanceCaptureReport().contains("Not presented FPS"));
    panel->stopPerformanceCapture();expect(!panel->performanceCaptureStats().active);
    expect(captureEQPreset(p->apvts,after));expectEquals(encodeEQPreset(after),encodeEQPreset(before));
    expectEquals(p->getLatencySamples(),latency);
 }
 begin("MAR global parameter history across module views");
 auto* input=p->apvts.getParameter(synthcat::params::id::inputGain);
 auto* drive=p->apvts.getParameter(synthcat::params::id::limiterDrive);
 expect(input&&drive);
 if(input&&drive){
    const float i0=input->getValue(),d0=drive->getValue();
    const float i1=input->convertTo0to1(3.f),d1=drive->convertTo0to1(6.f);
    input->beginChangeGesture();input->setValueNotifyingHost(input->convertTo0to1(1.f));input->setValueNotifyingHost(i1);input->endChangeGesture();
    e->setLimiterVisible(true);
    drive->beginChangeGesture();drive->setValueNotifyingHost(d1);drive->endChangeGesture();
    e->refreshHistoryButtons();expect(undoButton&&undoButton->isVisible()&&undoButton->isEnabled());
    expect(e->replayEdit(false));expectWithinAbsoluteError(drive->getValue(),d0,1.e-6f);expectWithinAbsoluteError(input->getValue(),i1,1.e-6f);
    expect(e->replayEdit(false));expectWithinAbsoluteError(input->getValue(),i0,1.e-6f);
    expect(e->replayEdit(true));expectWithinAbsoluteError(input->getValue(),i1,1.e-6f);
    expect(e->replayEdit(true));expectWithinAbsoluteError(drive->getValue(),d1,1.e-6f);
    input->setValueNotifyingHost(input->convertTo0to1(-3.f));
    expect(!e->replayEdit(false));
 }
 begin("Floating island fades only while a graph band is dragged over it");
 EQPresetState dragPreset;dragPreset.controls.base.bands[0][enabled]=1.f;
 dragPreset.controls.base.bands[0][hz]=1000.f;
 expect(p->applyEQPreset(dragPreset).wasOk());
 e->setEQVisible(true);e->setSize(1400,800);panel->setAdvancedInspectorVisible(false);
 panel->resetFrequencyView();panel->setVerticalRange(30.);
 panel->setFloatingControls(true);panel->selectGraphNode(0,Action::select);panel->refreshNow();
 auto* dragIsland=panel->findChildWithID("eq_band_island");
 expect(dragIsland&&dragIsland->isVisible());if(!dragIsland)return;
 expect(panel->moveFloatingControls(10000,10000));
 const auto plot=panel->graphBounds();
 const juce::Point<float> start{plot.getX()+plot.getWidth()*float(synthcat::gui::EQGraphScale(48000.).x(1000.)),plot.getCentreY()};
 const auto inside=dragIsland->getBounds().getCentre().toFloat();
 const juce::Point<float> outside{plot.getX()+10.f,plot.getY()+10.f};
 expect(!dragIsland->getBounds().toFloat().contains(start));
 const auto now=juce::Time::getCurrentTime();
 auto event=[&](juce::Point<float> pt,bool down,bool dragged){
     return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(),pt,
       juce::ModifierKeys(down?juce::ModifierKeys::leftButtonModifier:0),0.f,0.f,0.f,0.f,0.f,
       panel,panel,now,start,now,1,dragged);
 };
 auto alpha=[&](bool faded){
     for(auto* c:std::array<juce::Component*,7>{dragIsland,sel,shape,on,hzControl,gainControl,qControl})
         expect(faded?c->getAlpha()<=.25f:c->getAlpha()==1.f);
 };
 alpha(false);panel->mouseMove(event(inside,false,false));alpha(false);
 panel->mouseDown(event(start,true,false));panel->mouseDrag(event(inside,true,true));alpha(true);
 panel->mouseDrag(event(outside,true,true));alpha(false);
 panel->mouseDrag(event(inside,true,true));alpha(true);
 if(const auto* dir=std::getenv("SYNTHCAT_SCREENSHOT_DIR")){
    juce::File folder{juce::String(dir)};folder.createDirectory();auto file=folder.getChildFile("editor_eq_island_drag.png");file.deleteFile();
    if(auto stream=file.createOutputStream())expect(juce::PNGImageFormat().writeImageToStream(e->createComponentSnapshot(e->getLocalBounds(),true,1.f),*stream));
 }
 panel->mouseUp(event(inside,false,true));alpha(false);
 expectEquals(p->getLatencySamples(),spectralLatency);
 e->setEQVisible(false);expect(!panel->isVisible());expect((p->eqProgrammeToken()&1u)==0u);editor.reset();p->releaseResources();
}
};static EQPanelRenderTests instance;
}
