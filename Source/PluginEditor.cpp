#include "PluginEditor.h"
#include "GUI/Theme/Colours.h"

#include <BinaryData.h>
#include "SynthCatBuildRevision.h"

namespace t = synthcat::theme;
namespace pid = synthcat::params::id;
namespace { constexpr const char* processingIds[]={"saturation","compressor","transient_shaper","multiband","eq","limiter"}; }

SynthCatEditor::SynthCatEditor (SynthCatProcessor& p)
    : juce::AudioProcessorEditor (&p),
      processor (p),
      inputKnob  (p.apvts, pid::inputGain,  "INPUT GAIN",  "Gain applied before the processing chain (-24 to +24 dB). Double-click to reset."),
      outputKnob (p.apvts, pid::limiterOutputTrim, "OUTPUT TRIM", "Final attenuation (-24 to 0 dB). Remains active in local limiter bypass, not global bypass. Double-click to reset."),
      inputMeter  (p.inputPeak,  "IN"),
      outputMeter (p.outputPeak, "OUT"),
      loudnessPanel (p),
      analysisPanel (p),
      saturationPanel (p.apvts, p.getActiveSaturationFactor()),
      limiterPanel (p),
      compressorPanel (p),
      transientPanel (p),
      bypassAttachment (p.apvts, pid::globalBypass, bypassButton)
{
    setLookAndFeel (&lookAndFeel);

    logo = juce::ImageCache::getFromMemory (BinaryData::synthcat_logo_png, BinaryData::synthcat_logo_pngSize);

    undoButton.setComponentID("mar_undo");redoButton.setComponentID("mar_redo");
    undoButton.setTitle("Undo");redoButton.setTitle("Redo");
    undoButton.setTooltip("Undo MAR edit (Ctrl/Cmd+Z)");redoButton.setTooltip("Redo MAR edit (Ctrl/Cmd+Shift+Z)");
    undoButton.onClick=[this]{replayEdit(false);};redoButton.onClick=[this]{replayEdit(true);};
    addAndMakeVisible(undoButton);addAndMakeVisible(redoButton);
    setWantsKeyboardFocus(true);
    bypassButton.setComponentID(pid::globalBypass);
    bypassButton.setTooltip ("Global bypass. Crossfades to the unprocessed (latency-aligned) signal over 20 ms so it never clicks.");

    latencyLabel.setComponentID("processor_latency");
    latencyLabel.setJustificationType (juce::Justification::centredLeft);
    latencyLabel.setFont (juce::Font (juce::FontOptions (11.0f)));
    latencyLabel.setTooltip ("Latency reported to the host, in samples and milliseconds.");

    for (juce::Component* c : { (juce::Component*) &inputKnob, (juce::Component*) &outputKnob,
                                (juce::Component*) &inputMeter, (juce::Component*) &outputMeter,
                                (juce::Component*) &loudnessPanel,
                                (juce::Component*) &bypassButton, (juce::Component*) &latencyLabel })
        addAndMakeVisible (c);

    addChildComponent (analysisPanel);
    addChildComponent (limiterPanel);
    addChildComponent (compressorPanel);
    addChildComponent (transientPanel);
    addChildComponent (saturationPanel);
    if (p.apvts.getParameter (pid::multibandBypass))
    {
        multibandPanel = std::make_unique<synthcat::gui::ThreeBandPanel> (p);
        addChildComponent (*multibandPanel);
    }

    if (p.apvts.getParameter (synthcat::eq::hostBudgetId))
    {
        eqPanel = std::make_unique<synthcat::gui::EQPanel> (p, juce::ImageCache::getFromMemory (BinaryData::fineq_logo_png, BinaryData::fineq_logo_pngSize));
        addChildComponent (*eqPanel);
    }

    auto setupAnalysisTab = [this] (synthcat::gui::NavigationTab& tab, const char* id, int index)
    {
        tab.setComponentID (id);
        tab.onClick = [this, index] { selectAnalysis (index); };
        addChildComponent (tab);
    };
    setupAnalysisTab (loudnessTab, "loudness_view", 0);
    setupAnalysisTab (spectrumTab, "spectrum_view", 1);
    setupAnalysisTab (stereoTab, "stereo_view", 2);
    auto setupProcessingTab = [this] (synthcat::gui::NavigationTab& tab, const char* componentId, const char* moduleId)
    {
        tab.setComponentID (componentId);
        const juce::String id (moduleId);
        tab.onClick = [this, id] { selectProcessing (id); };
        if (tab.isMovable())
        {
            tab.onDragBegin = [this, id] { beginTabDrag (id); };
            tab.onDragMove = [this] (juce::Point<int> pt) { updateTabDrag (pt); };
            tab.onDragEnd = [this] (juce::Point<int> pt) { endTabDrag (pt); };
            tab.onKeyboardMove = [this, id] (int delta) { moveTabBy (id, delta); };
        }
        addChildComponent (tab);
    };
    setupProcessingTab (saturationTab, "saturation_view", "saturation");
    setupProcessingTab (compressorTab, "compressor_view", "compressor");
    setupProcessingTab (transientTab, "transient_view", "transient_shaper");
    if (multibandPanel) setupProcessingTab (multibandTab, "multiband_view", "multiband");
    if (eqPanel) setupProcessingTab (eqTab, "eq_view", "eq");
    setupProcessingTab (limiterTab, "limiter_view", "limiter");
    tabsBack.setComponentID ("tabs_scroll_left");
    tabsForward.setComponentID ("tabs_scroll_right");
    tabsBack.setTooltip ("Show earlier tabs");
    tabsForward.setTooltip ("Show later tabs");
    tabsBack.onClick = [this] { scrollTabs (-1); };
    tabsForward.onClick = [this] { scrollTabs (1); };
    addChildComponent (tabsBack);
    addChildComponent (tabsForward);

    analysisModeButton.setComponentID ("analysis_mode");
    processingModeButton.setComponentID ("processing_mode");
    analysisModeButton.onClick = [this] { showMode (false); };
    processingModeButton.onClick = [this] { showMode (true); };
    for (auto* button : { &analysisModeButton, &processingModeButton })
    {
        button->setColour (juce::TextButton::buttonColourId, t::track);
        button->setColour (juce::TextButton::buttonOnColourId, t::cyan.darker (0.85f));
        button->setColour (juce::TextButton::textColourOnId, t::text);
        button->setColour (juce::TextButton::textColourOffId, t::textDim);
        addAndMakeVisible (button);
    }
    routingStatus.setComponentID ("chain_status");
    routingStatus.setFont (juce::Font (juce::FontOptions (10.0f)));
    routingStatus.setJustificationType (juce::Justification::centredRight);
    routingStatus.setTooltip ("Requested tab order is saved; audio adopts it on processing. Routing changes temporarily use aligned dry audio.");
    addChildComponent (routingStatus);
    resetOrderButton.setComponentID ("chain_reset");
    resetOrderButton.setTooltip ("Restore the original routing order without resetting parameters.");
    resetOrderButton.onClick = [this] { resetOrder(); };
    addChildComponent (resetOrderButton);
    monitorSelector.addItem ("Stereo", 1);
    monitorSelector.addItem ("Mid solo", 2);
    monitorSelector.addItem ("Side solo", 3);
    monitorSelector.setSelectedId (1, juce::dontSendNotification);
    monitorSelector.setTooltip ("Temporary audible monitor. Mid=(L+R)/2 or Side=(L-R)/2, both in dual mono. All meters show the master before audition. Return to Stereo before exporting.");
    monitorSelector.onChange = [this]
    {
        processor.setMonitorMode (static_cast<SynthCatProcessor::MonitorMode> (monitorSelector.getSelectedId()-1));
        timerCallback();
    };
    addAndMakeVisible (monitorSelector);
    monitorWarning.setFont (juce::Font (juce::FontOptions (11.0f)));
    monitorWarning.setColour (juce::Label::textColourId, t::warning);
    monitorWarning.setJustificationType (juce::Justification::centredLeft);
    monitorWarning.setTooltip ("Audition changes the audible signal. Host-declared offline rendering disables it, but real-time exports may not be detectable.");
    addAndMakeVisible (monitorWarning);
    const auto previousView=processor.getEditorNavigation();
    const auto restoredId=juce::String(processingIds[std::min(previousView.module,5u)]);
    if(tabFor(restoredId)!=nullptr)selectedProcessing=restoredId;
    processingMode=previousView.processing;
    const auto previousSize=processor.getEditorSize();
    setResizeLimits (SynthCatProcessor::editorMinWidth, SynthCatProcessor::editorMinHeight,
                     SynthCatProcessor::editorMaxWidth, SynthCatProcessor::editorMaxHeight);
    setResizable (true, true);
    setSize (previousSize.width, previousSize.height);

    updateViews();
    processor.parameterHistory.startSession(processor,processor.apvts);
    timerCallback();
    startTimerHz (4);
}

SynthCatEditor::~SynthCatEditor()
{
    stopTimer();
    if(eqPanel)eqPanel->finishGroupDrag();
    compressorPanel.endCurveEdit();
    processor.parameterHistory.stopSession();
    processor.setMonitorMode (SynthCatProcessor::MonitorMode::Stereo);
    setLookAndFeel (nullptr);
}

// Existing programmatic view entry points remain compatible with render tests.
void SynthCatEditor::setAnalysisVisible (bool visible) { selectAnalysis (visible ? (processor.getDisplayPreferences().scope ? 2 : 1) : 0); }
void SynthCatEditor::setStereoViewVisible (bool visible) { selectAnalysis (visible ? 2 : 1); }
void SynthCatEditor::setSaturationVisible (bool visible) { if (visible) selectProcessing ("saturation"); else if (processingMode && selectedProcessing == "saturation") showMode (false); }
void SynthCatEditor::setLimiterVisible (bool visible) { if (visible) selectProcessing ("limiter"); else if (processingMode && selectedProcessing == "limiter") showMode (false); }
void SynthCatEditor::setCompressorVisible (bool visible) { if (visible) selectProcessing ("compressor"); else if (processingMode && selectedProcessing == "compressor") showMode (false); }
void SynthCatEditor::setTransientVisible (bool visible) { if (visible) selectProcessing ("transient_shaper"); else if (processingMode && selectedProcessing == "transient_shaper") showMode (false); }
void SynthCatEditor::setMultibandVisible (bool visible) { if (visible && multibandPanel) selectProcessing ("multiband"); else if (processingMode && selectedProcessing == "multiband") showMode (false); }

void SynthCatEditor::setEQVisible (bool visible) { if (visible && eqPanel) selectProcessing ("eq"); else if (processingMode && selectedProcessing == "eq") showMode (false); }

synthcat::gui::NavigationTab* SynthCatEditor::tabFor (const juce::String& id)
{
    if (id == "saturation") return &saturationTab;
    if (id == "compressor") return &compressorTab;
    if (id == "transient_shaper") return &transientTab;
    if (id == "multiband" && multibandPanel) return &multibandTab;
    if (id == "eq" && eqPanel) return &eqTab;
    if (id == "limiter") return &limiterTab;
    return nullptr;
}

int SynthCatEditor::getControlParameterIndex(juce::Component& component)
{
    if(!isParentOf(&component))return -1;
    // Resolve the live selected EQ band/region, not a cached parameter index.
    for(auto* c=&component;c&&c!=this;c=c->getParentComponent()){
        auto* parameter=eqPanel?eqPanel->parameterForControl(*c):nullptr;
        if(!parameter)parameter=processor.apvts.getParameter(c->getComponentID());
        if(parameter)return parameter->isAutomatable()?parameter->getParameterIndex():-1;
    }
    return -1;
}

void SynthCatEditor::showMode (bool processing)
{
    cancelTabDrag();
    processingMode = processing;
    unsigned index=0;
    for(unsigned i=0;i<6;++i)if(selectedProcessing==processingIds[i]){index=i;break;}
    processor.setEditorNavigation({processingMode,index});
    updateViews();
}

void SynthCatEditor::selectProcessing (const juce::String& id)
{
    if (tabFor (id) == nullptr) return;
    selectedProcessing = id;
    showMode (true);
}

void SynthCatEditor::selectAnalysis (int index)
{
    // Sync saved controls before changing the scope bit, including while hidden.
    analysisPanel.refreshNow();
    if (index != 0) analysisPanel.setStereoVisible (index == 2);
    processor.setAnalysisVisible (index != 0);
    showMode (false);
}

void SynthCatEditor::updateViews()
{
    const bool analysis = processor.getAnalysisVisible();
    loudnessPanel.setVisible (!processingMode && !analysis);
    analysisPanel.setVisible (!processingMode && analysis);
    saturationPanel.setVisible (processingMode && selectedProcessing == "saturation");
    compressorPanel.setVisible (processingMode && selectedProcessing == "compressor");
    transientPanel.setVisible (processingMode && selectedProcessing == "transient_shaper");
    limiterPanel.setVisible (processingMode && selectedProcessing == "limiter");
    if (multibandPanel) multibandPanel->setVisible (processingMode && selectedProcessing == "multiband");
    if (eqPanel) eqPanel->setVisible (processingMode && selectedProcessing == "eq");
    analysisModeButton.setToggleState (!processingMode, juce::dontSendNotification);
    processingModeButton.setToggleState (processingMode, juce::dontSendNotification);
    for (auto* tab : { &loudnessTab, &spectrumTab, &stereoTab }) tab->setVisible (!processingMode);
    for (auto* tab : { &saturationTab, &compressorTab, &transientTab, &limiterTab }) tab->setVisible (processingMode);
    if (multibandPanel) multibandTab.setVisible (processingMode);
    if (eqPanel) eqTab.setVisible (processingMode);
    routingStatus.setVisible (processingMode);
    resetOrderButton.setVisible (processingMode);
    refreshNavigation();
    resized();
    if (analysisPanel.isVisible()) analysisPanel.refreshNow();
    if (saturationPanel.isVisible()) saturationPanel.refreshNow();
    if (compressorPanel.isVisible()) compressorPanel.refreshNow();
    if (transientPanel.isVisible()) transientPanel.refreshNow();
    if (limiterPanel.isVisible()) limiterPanel.refreshNow();
    if (multibandPanel && multibandPanel->isVisible()) multibandPanel->refreshNow();
}

juce::StringArray SynthCatEditor::freeOrder (const juce::StringArray& order) const
{
    juce::StringArray result;
    for (const auto& id : order)
        if (processor.getChain().getModuleInfo (processor.getChain().findModule (id)).anchor == synthcat::dsp::Anchor::None)
            result.add (id);
    return result;
}

void SynthCatEditor::refreshNavigation()
{
    auto& chain = processor.getChain();
    const auto next = chain.getRequestedOrder();
    if (next != requestedOrder)
    {
        if (draggedId.isNotEmpty() && next != dragOrder) cancelTabDrag();
        requestedOrder = next;
        layoutTabs();
    }
    const auto active = chain.getActiveOrder();
    const bool transitioning = chain.isTransitioning();
    const bool pending = next != active;
    routingStatus.setText (transitioning ? "TRANSITIONING" : pending ? "PENDING" : "ORDER APPLIED", juce::dontSendNotification);
    routingStatus.setColour (juce::Label::textColourId, transitioning || pending ? t::warning : t::textDim);
    resetOrderButton.setEnabled (next != chain.sanitiseOrder (juce::StringArray()));
    const bool analysis = processor.getAnalysisVisible(), scope = processor.getDisplayPreferences().scope;
    loudnessTab.setToggleState (!analysis, juce::dontSendNotification);
    spectrumTab.setToggleState (analysis && !scope, juce::dontSendNotification);
    stereoTab.setToggleState (analysis && scope, juce::dontSendNotification);
    for (const auto& id : requestedOrder)
        if (auto* tab = tabFor (id)) tab->setToggleState (id == selectedProcessing, juce::dontSendNotification);
}

void SynthCatEditor::layoutTabs (bool revealSelected)
{
    juce::Array<synthcat::gui::NavigationTab*> tabs;
    if (!processingMode)
    {
        tabs.add (&loudnessTab); tabs.add (&spectrumTab); tabs.add (&stereoTab);
    }
    else
        for (const auto& id : requestedOrder)
            if (auto* tab = tabFor (id)) tabs.add (tab);

    int fullWidth = 110, compactWidth = synthcat::gui::TabStripLayout::minCellWidth;
    int selected = -1;
    const auto analysis = processor.getAnalysisSettings();
    for (int i=0; i<tabs.size(); ++i)
    {
        auto* tab = tabs[i];
        fullWidth = std::max (fullWidth, tab->requiredCellWidth (false));
        compactWidth = std::max (compactWidth, tab->requiredCellWidth (true));
        if (processingMode ? tab == tabFor (selectedProcessing)
                           : i == (!analysis.analysisVisible ? 0 : analysis.display.scope ? 2 : 1))
            selected = i;
    }
    auto& first = processingMode ? processingFirst : analysisFirst;
    const auto plan = synthcat::gui::TabStripLayout::calculate (tabBounds.getWidth(), tabs.size(),
                                 fullWidth, compactWidth, first, revealSelected ? selected : -1);
    first = plan.first;
    auto area = tabBounds;
    tabsBack.setVisible (plan.overflow);
    tabsForward.setVisible (plan.overflow);
    if (plan.overflow)
    {
        const int arrow = std::min (synthcat::gui::TabStripLayout::arrowWidth, area.getWidth()/2);
        tabsBack.setBounds (area.removeFromLeft (arrow).reduced (1,1));
        tabsForward.setBounds (area.removeFromRight (arrow).reduced (1,1));
        tabsBack.setEnabled (first > 0);
        tabsForward.setEnabled (plan.count > 0 && first + plan.count < tabs.size());
    }

    int remaining = plan.count;
    for (int i=0; i<tabs.size(); ++i)
    {
        auto* tab = tabs[i];
        tab->setCompact (plan.compact);
        const bool visible = plan.contains (i);
        if (visible)
        {
            tab->setBounds (area.removeFromLeft (area.getWidth()/remaining).reduced (1,0));
            --remaining;
        }
        else tab->setBounds ({});
        tab->setVisible (visible);
    }
    repaint (tabBounds);
}

void SynthCatEditor::scrollTabs (int delta)
{
    if (draggedId.isNotEmpty()) return;
    auto& first = processingMode ? processingFirst : analysisFirst;
    first = std::max (0, first + delta);
    layoutTabs (false);
}

void SynthCatEditor::cancelTabDrag()
{
    draggedId.clear();
    dragOrder.clear();
    dragTarget = -1;
    repaint (tabBounds);
}

void SynthCatEditor::beginTabDrag (const juce::String& id)
{
    cancelTabDrag();
    if (!processingMode || tabFor (id) == nullptr || !tabFor (id)->isMovable() || !tabFor (id)->isVisible()) return;
    dragOrder = processor.getChain().getRequestedOrder();
    if (dragOrder != requestedOrder) { refreshNavigation(); return; }
    dragTarget = freeOrder (dragOrder).indexOf (id);
    if (dragTarget >= 0) draggedId = id;
}

void SynthCatEditor::updateTabDrag (juce::Point<int> position)
{
    if (draggedId.isEmpty()) return;
    if (!processingMode || processor.getChain().getRequestedOrder() != dragOrder)
    {
        cancelTabDrag();
        refreshNavigation();
        return;
    }
    // Outside the tab band vertically: no drop. Horizontally clamp to free modules.
    if (position.y < tabBounds.getY()-20 || position.y > tabBounds.getBottom()+20)
        dragTarget = -1;
    else
    {
        const auto free = freeOrder (dragOrder);
        // In overflow, only whole, visible free tabs are drop destinations.
        // Scroll first (or use Alt+Left/Right) to reach another part of the strip.
        dragTarget = -1;
        for (int i=0; i<free.size(); ++i)
            if (auto* tab = tabFor (free[i]); tab != nullptr && tab->isVisible())
            {
                dragTarget = i;
                if (position.x < tab->getRight()) break;
            }
    }
    repaint (tabBounds.expanded (0,2));
    for (const auto& id : dragOrder) if (auto* tab = tabFor (id)) tab->repaint();
}

void SynthCatEditor::endTabDrag (juce::Point<int> position)
{
    updateTabDrag (position);
    const auto id = draggedId;
    const int target = dragTarget;
    cancelTabDrag();
    if (id.isNotEmpty() && target >= 0) moveTab (id, target);
}

void SynthCatEditor::moveTab (const juce::String& id, int target)
{
    auto& chain = processor.getChain();
    const auto current = chain.getRequestedOrder();
    if (!processingMode || current != requestedOrder) { refreshNavigation(); return; }
    auto free = freeOrder (current);
    const int from = free.indexOf (id);
    if (from < 0 || target < 0 || target >= free.size() || from == target) return;
    free.remove (from);
    free.insert (target, id);
    auto candidate = current;
    int j=0;
    for (int i=0; i<current.size(); ++i)
        if (chain.getModuleInfo (chain.findModule (current[i])).anchor == synthcat::dsp::Anchor::None)
            candidate.set (i, free[j++]);
    if (chain.requestOrder (candidate))
    {
        selectedProcessing = id;
        updateViews();
        processor.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged (true));
    }
}

void SynthCatEditor::moveTabBy (const juce::String& id, int delta)
{
    const auto free = freeOrder (processor.getChain().getRequestedOrder());
    const int from = free.indexOf (id);
    if (from >= 0) moveTab (id, from+delta);
}

void SynthCatEditor::resetOrder()
{
    cancelTabDrag();
    auto& chain = processor.getChain();
    const auto defaults = chain.sanitiseOrder (juce::StringArray());
    const bool changed = defaults != chain.getRequestedOrder() && chain.requestOrder (defaults);
    refreshNavigation();
    if (changed) processor.updateHostDisplay (juce::AudioProcessorListener::ChangeDetails{}.withNonParameterStateChanged (true));
}

void SynthCatEditor::refreshHistoryButtons()
{
    undoButton.setEnabled(processor.parameterHistory.canUndo());
    redoButton.setEnabled(processor.parameterHistory.canRedo());
}

bool SynthCatEditor::replayEdit(bool redo)
{
    if(eqPanel)eqPanel->finishGroupDrag();
    const bool ok=processor.replayParameterEdit(redo);
    refreshMetersNow();
    return ok;
}

bool SynthCatEditor::keyPressed(const juce::KeyPress& key)
{
    if(!hasKeyboardFocus(true)||!key.getModifiers().isCommandDown()||key.getModifiers().isAltDown())return false;
    if(dynamic_cast<juce::TextEditor*>(juce::Component::getCurrentlyFocusedComponent()))return false;
    const auto code=key.getKeyCode();
    if(code=='Z'||code=='z'){replayEdit(key.getModifiers().isShiftDown());return true;}
    if((code=='Y'||code=='y')&&!key.getModifiers().isShiftDown()){replayEdit(true);return true;}
    return false;
}

void SynthCatEditor::timerCallback()
{
    refreshHistoryButtons();
    refreshNavigation();
    if (!processingMode && analysisPanel.isVisible() != processor.getAnalysisVisible()) updateViews();
    const auto mode = processor.getMonitorMode();
    const bool audition = mode != SynthCatProcessor::MonitorMode::Stereo || processor.monitorIsActive() || processor.bandSoloRequested() || processor.bandSoloActive();
    monitorSelector.setSelectedId (1+static_cast<int> (mode), juce::dontSendNotification);
    monitorSelector.setEnabled (!bypassButton.getToggleState() && processor.getMainBusNumInputChannels() == 2);
    monitorWarning.setText (audition ? "AUDITION ON - METERS PRE-MONITOR" : "MONITOR", juce::dontSendNotification);
    refreshLatencyLabel();
}

void SynthCatEditor::refreshLatencyLabel()
{
    const auto latency=processor.getLatencyDisplay();
    latencyLabel.setText ("LATENCY  " + juce::String (latency.samples) + " smp  /  " + juce::String (latency.milliseconds, 2) + " ms",
                          juce::dontSendNotification);
}

SynthCatEditor::Layout SynthCatEditor::computeLayout() const
{
    Layout l;
    auto area = getLocalBounds();
    l.header = area.removeFromTop (juce::roundToInt (getHeight() * 0.11f));
    l.footer = area.removeFromBottom (54 + juce::jlimit (0, 12, (getHeight()-560)/20));
    area = area.reduced (14, 10);
    l.left  = area.removeFromLeft (juce::jlimit (250, 340, area.getWidth() / 3));
    area.removeFromLeft (12);
    l.right = area;
    return l;
}

void SynthCatEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (t::backgroundHi, 0.0f, 0.0f,
                                             t::background, 0.0f, (float) getHeight(), false));
    g.fillAll();

    const auto l = computeLayout();

    g.setColour (t::panel);
    g.fillRect (l.header);
    g.setColour (t::cyan.withAlpha (0.8f));
    g.fillRect (l.header.getX(), l.header.getBottom() - 2, l.header.getWidth(), 2);

    const auto logoArea = l.header.reduced (16, l.header.getHeight() / 5).withWidth (juce::roundToInt (l.header.getHeight() * 2.4f));
    g.drawImageWithin (logo, logoArea.getX(), logoArea.getY(), logoArea.getWidth(), logoArea.getHeight(),
                       juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);

    g.setColour (t::textDim);
    g.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 18.0f, l.header.getHeight() * 0.28f))));
    g.drawText ("MASTERING TOOLKIT", logoArea.getRight() + 12, l.header.getY(), 260, l.header.getHeight(),
                juce::Justification::centredLeft);

    // Build provenance is refreshed at build time, including incremental builds.
    auto buildArea = l.header.withTrimmedLeft (logoArea.getRight()+272-l.header.getX()).withTrimmedRight (214).reduced (8, 0);
    g.setColour (t::textDim);
    g.setFont (juce::Font (juce::FontOptions (11.0f)));
    g.drawFittedText (juce::String ("v") + JucePlugin_VersionString + SYNTHCAT_RELEASE_SUFFIX + " / " + SYNTHCAT_BUILD_REVISION,
                      buildArea, juce::Justification::centredRight, 1, 0.7f);

    // panel behind the gain controls and level meters
    g.setColour (t::panel);
    g.fillRoundedRectangle (l.left.toFloat(), 8.0f);
    g.setColour (t::panelEdge);
    g.drawRoundedRectangle (l.left.toFloat().reduced (0.5f), 8.0f, 1.0f);
}

void SynthCatEditor::paintOverChildren (juce::Graphics& g)
{
    if (draggedId.isEmpty() || dragTarget < 0 || !processingMode) return;
    const auto free = freeOrder (dragOrder);
    if (dragTarget >= free.size()) return;
    if (auto* tab = tabFor (free[dragTarget]))
    {
        const int from = free.indexOf (draggedId);
        const int x = dragTarget > from ? tab->getRight()-2 : tab->getX()+2;
        g.setColour (t::cyan);
        g.fillRect (x-1, tabBounds.getY()+2, 3, tabBounds.getHeight()-4);
    }
}

void SynthCatEditor::resized()
{
    // Do not remember temporary zero-sized bounds during host/editor lifecycle.
    if (getWidth()>0 && getHeight()>0)
        processor.setEditorSize({getWidth(),getHeight()});
    if (draggedId.isNotEmpty()) cancelTabDrag();
    const auto l = computeLayout();

    auto header = l.header;
    bypassButton.setBounds (header.removeFromRight (110).reduced (10, header.getHeight() / 4));
    redoButton.setBounds(header.removeFromRight(42).reduced(3,header.getHeight()/4));
    undoButton.setBounds(header.removeFromRight(42).reduced(3,header.getHeight()/4));
    auto footer = l.footer.reduced (20, 0);
    auto nav = footer.removeFromTop (footer.getHeight()-24);
    analysisModeButton.setBounds (nav.removeFromLeft (nav.getWidth()/2).reduced (2,1));
    processingModeButton.setBounds (nav.reduced (2,1));
    footer.removeFromRight (8);
    monitorSelector.setBounds (footer.removeFromRight (122).reduced (0, 1));
    footer.removeFromRight (8);
    latencyLabel.setBounds (footer.removeFromLeft (210));
    if (processingMode)
    {
        auto routing = footer.removeFromRight (200);
        resetOrderButton.setBounds (routing.removeFromRight (96).reduced (2,2));
        routingStatus.setBounds (routing.reduced (2,1));
    }
    monitorWarning.setBounds (footer);

    auto left = l.left.reduced (12);
    const int meterWidth = juce::jlimit (28, 44, left.getWidth() / 7);
    inputMeter.setBounds  (left.removeFromLeft (meterWidth));
    outputMeter.setBounds (left.removeFromRight (meterWidth));
    left.reduce (8, 0);
    const int half = left.getHeight() / 2;
    inputKnob.setBounds  (left.removeFromTop (half).reduced (4));
    outputKnob.setBounds (left.reduced (4));

    auto content = l.right;
    tabBounds = content.removeFromTop (26);
    layoutTabs();
    loudnessPanel.setBounds (content);
    analysisPanel.setBounds (content);
    saturationPanel.setBounds (content);
    limiterPanel.setBounds (content);
    compressorPanel.setBounds (content);
    transientPanel.setBounds (content);
    if (multibandPanel) multibandPanel->setBounds (content);
    if (eqPanel) eqPanel->setBounds (content);
}
