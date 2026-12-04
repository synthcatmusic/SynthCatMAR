#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace synthcat::gui {
// Request the host's real VST3 parameter menu. The wrapper's null-menu guard
// is applied in the generated JUCE wrapper source by CMake. The menu's actions
// own their host references, so the temporary context object need not survive.
inline juce::PopupMenu makeHostParameterMenu(juce::AudioProcessorEditor& editor,const juce::AudioProcessorParameter& parameter)
{
    juce::PopupMenu menu;
    if(!parameter.isAutomatable())return menu;
    if(auto* context=editor.getHostContext())
        if(auto hostMenu=context->getContextMenuForParameter(&parameter))
            menu=hostMenu->getEquivalentPopupMenu();
    if(menu.getNumItems()==0){
        const auto name=parameter.getName(128);
        menu.addSectionHeader(name);
        menu.addItem("Host menu unavailable - use Browse parameters",false,false,[]{});
        menu.addItem("Copy parameter name",[name]{juce::SystemClipboard::copyTextToClipboard(name);});
    }
    return menu;
}
inline void showHostParameterMenu(juce::Component& control)
{
    auto* editor=control.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if(!editor)return;
    const auto index=editor->getControlParameterIndex(control);
    const auto& parameters=editor->getAudioProcessor()->getParameters();
    if(index<0||index>=parameters.size()||!parameters[index])return;
    auto menu=makeHostParameterMenu(*editor,*parameters[index]);
    if(menu.getNumItems()>0)
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&control).withMousePosition());
}

// Consume the entire popup gesture, not only mouseDown: a Slider's default
// mouseDown would otherwise move its value, and a Button could trigger on up.
template<class Base> class HostParameterControl:public Base {
public:
    using Base::Base;
    void mouseDown(const juce::MouseEvent& e) override {
        popupGesture=e.mods.isPopupMenu();
        if(popupGesture){if(this->isEnabled())showHostParameterMenu(*this);return;}
        Base::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override {if(!popupGesture)Base::mouseDrag(e);}
    void mouseUp(const juce::MouseEvent& e) override {if(!popupGesture)Base::mouseUp(e);}
    void mouseDoubleClick(const juce::MouseEvent& e) override {if(!popupGesture&&!e.mods.isPopupMenu())Base::mouseDoubleClick(e);}
private:
    bool popupGesture=false;
};
using HostSlider=HostParameterControl<juce::Slider>;
using HostComboBox=HostParameterControl<juce::ComboBox>;
using HostToggleButton=HostParameterControl<juce::ToggleButton>;
}
