#include "PluginEditor.h"
#include "GUI/Theme/Colours.h"

#include <BinaryData.h>

namespace t = synthcat::theme;
namespace pid = synthcat::params::id;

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
      signalChainPanel (p.getChain()),
      bypassAttachment (p.apvts, pid::globalBypass, bypassButton)
{
    setLookAndFeel (&lookAndFeel);

    logo = juce::ImageCache::getFromMemory (BinaryData::synthcat_logo_png, BinaryData::synthcat_logo_pngSize);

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
    addAndMakeVisible (analysisViewButton);
    addChildComponent (limiterPanel);
    addAndMakeVisible (limiterViewButton);
    limiterViewButton.setTooltip ("Show limiter controls or return to the previous analysis view.");
    limiterViewButton.onClick = [this] { setLimiterVisible (!limiterVisible); };
    addChildComponent (compressorPanel);
    addAndMakeVisible (compressorViewButton);
    compressorViewButton.setTooltip ("Show compressor controls or return to analysis.");
    compressorViewButton.onClick = [this] { setCompressorVisible (!compressorVisible); };
    addChildComponent (transientPanel);
    addAndMakeVisible (transientViewButton);
    transientViewButton.setComponentID("transient_view");
    transientViewButton.setTooltip("Show transient shaper controls or return to analysis.");
    transientViewButton.onClick = [this] { setTransientVisible (!transientVisible); };
    if (p.apvts.getParameter(pid::multibandBypass)) {
        multibandPanel=std::make_unique<synthcat::gui::ThreeBandPanel>(p);
        addChildComponent(*multibandPanel);
        addAndMakeVisible(multibandViewButton);
        multibandViewButton.setComponentID("multiband_view");
        multibandViewButton.onClick=[this]{setMultibandVisible(!multibandPanel->isVisible());};
    }
    addChildComponent (saturationPanel);
    addAndMakeVisible (saturationViewButton);
    saturationViewButton.setTooltip ("Show saturation controls or return to the previous analysis view.");
    saturationViewButton.onClick = [this] { setSaturationVisible (!saturationVisible); };
    addChildComponent (signalChainPanel);
    addAndMakeVisible (signalChainViewButton);
    signalChainViewButton.setComponentID ("signal_chain_view");
    signalChainViewButton.setTooltip ("Show the actual module routing order and move free modules.");
    signalChainViewButton.onClick = [this] { setSignalChainVisible (!signalChainPanel.isVisible()); };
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
    analysisViewButton.setTooltip ("Switch between loudness and spectral/stereo analysis.");
    analysisViewButton.onClick = [this] { setAnalysisVisible (!processor.getAnalysisVisible()); };
    setResizeLimits (880, 560, 1800, 1100);
    setResizable (true, true);
    setSize (1000, 580);

    applyAnalysisVisible (processor.getAnalysisVisible());
    timerCallback();
    startTimerHz (4);
}

SynthCatEditor::~SynthCatEditor()
{
    stopTimer();
    processor.setMonitorMode (SynthCatProcessor::MonitorMode::Stereo);
    setLookAndFeel (nullptr);
}

void SynthCatEditor::setAnalysisVisible (bool visible)
{
    processor.setAnalysisVisible (visible);
    setSignalChainVisible (false);
    setSaturationVisible (false);
    setLimiterVisible (false);
    setCompressorVisible (false);
    setTransientVisible (false);
    setMultibandVisible(false);
}

void SynthCatEditor::applyAnalysisVisible (bool visible)
{
    loudnessPanel.setVisible (!visible && !saturationVisible && !limiterVisible && !compressorVisible && !transientVisible && !(multibandPanel && multibandPanel->isVisible()) && !signalChainPanel.isVisible());
    analysisPanel.setVisible (visible && !saturationVisible && !limiterVisible && !compressorVisible && !transientVisible && !(multibandPanel && multibandPanel->isVisible()) && !signalChainPanel.isVisible());
    analysisViewButton.setButtonText (visible ? "LOUDNESS" : "SPECTRUM");
    if (analysisPanel.isVisible()) analysisPanel.refreshNow();
}

void SynthCatEditor::setSaturationVisible (bool visible)
{
    if (visible && signalChainPanel.isVisible()) setSignalChainVisible (false);
    saturationVisible = visible;
    if (visible)
    {
        setMultibandVisible(false);
        transientVisible=false; transientPanel.setVisible(false); transientViewButton.setButtonText("TRANSIENT");
        limiterVisible = false; limiterPanel.setVisible (false); limiterViewButton.setButtonText ("LIMITER");
        compressorVisible = false; compressorPanel.setVisible(false); compressorViewButton.setButtonText("COMPRESSOR");
    }
    saturationPanel.setVisible (visible);
    saturationViewButton.setButtonText (visible ? "RETURN" : "SATURATION");
    applyAnalysisVisible (processor.getAnalysisVisible());
    if (visible) saturationPanel.refreshNow();
}

void SynthCatEditor::setLimiterVisible (bool visible)
{
    if (visible && signalChainPanel.isVisible()) setSignalChainVisible (false);
    limiterVisible = visible;
    if (visible)
    {
        setMultibandVisible(false);
        transientVisible=false; transientPanel.setVisible(false); transientViewButton.setButtonText("TRANSIENT");
        saturationVisible = false; saturationPanel.setVisible (false); saturationViewButton.setButtonText ("SATURATION");
        compressorVisible = false; compressorPanel.setVisible(false); compressorViewButton.setButtonText("COMPRESSOR");
    }
    limiterPanel.setVisible (visible);
    limiterViewButton.setButtonText (visible ? "RETURN" : "LIMITER");
    applyAnalysisVisible (processor.getAnalysisVisible());
    if (visible) limiterPanel.refreshNow();
}

void SynthCatEditor::setCompressorVisible (bool visible)
{
    if (visible && signalChainPanel.isVisible()) setSignalChainVisible (false);
    compressorVisible = visible;
    if (visible)
    {
        setMultibandVisible(false);
        transientVisible=false; transientPanel.setVisible(false); transientViewButton.setButtonText("TRANSIENT");
        limiterVisible=false; limiterPanel.setVisible(false); limiterViewButton.setButtonText("LIMITER");
        saturationVisible=false; saturationPanel.setVisible(false); saturationViewButton.setButtonText("SATURATION");
    }
    compressorPanel.setVisible(visible);
    compressorViewButton.setButtonText(visible?"RETURN":"COMPRESSOR");
    applyAnalysisVisible(processor.getAnalysisVisible());
    if(visible) compressorPanel.refreshNow();
}

void SynthCatEditor::setTransientVisible (bool visible)
{
    if (visible && signalChainPanel.isVisible()) setSignalChainVisible (false);
    transientVisible=visible;
    if(visible){
        setMultibandVisible(false);
        saturationVisible=false; saturationPanel.setVisible(false); saturationViewButton.setButtonText("SATURATION");
        limiterVisible=false; limiterPanel.setVisible(false); limiterViewButton.setButtonText("LIMITER");
        compressorVisible=false; compressorPanel.setVisible(false); compressorViewButton.setButtonText("COMPRESSOR");
    }
    transientPanel.setVisible(visible);
    transientViewButton.setButtonText(visible?"RETURN":"TRANSIENT");
    applyAnalysisVisible(processor.getAnalysisVisible());
    if(visible)transientPanel.refreshNow();
}

void SynthCatEditor::setMultibandVisible(bool visible)
{
    if (!multibandPanel) return;
    if (visible && signalChainPanel.isVisible()) setSignalChainVisible (false);
    if (visible) {
        setSaturationVisible(false);setLimiterVisible(false);setCompressorVisible(false);setTransientVisible(false);
    }
    multibandPanel->setVisible(visible);
    multibandViewButton.setButtonText(visible?"RETURN":"MULTIBAND");
    applyAnalysisVisible(processor.getAnalysisVisible());
    if (visible) multibandPanel->refreshNow();
}

void SynthCatEditor::setSignalChainVisible (bool visible)
{
    if (visible)
    {
        setSaturationVisible (false);
        setLimiterVisible (false);
        setCompressorVisible (false);
        setTransientVisible (false);
        setMultibandVisible (false);
    }
    signalChainPanel.setVisible (visible);
    signalChainViewButton.setButtonText (visible ? "RETURN" : "SIGNAL CHAIN");
    applyAnalysisVisible (processor.getAnalysisVisible());
    if (visible) signalChainPanel.refreshNow();
}

void SynthCatEditor::timerCallback()
{
    if (signalChainPanel.isVisible()) signalChainPanel.refreshNow();
    if (!saturationVisible && !limiterVisible && !compressorVisible && !transientVisible && !(multibandPanel && multibandPanel->isVisible()) && !signalChainPanel.isVisible() && analysisPanel.isVisible() != processor.getAnalysisVisible())
        applyAnalysisVisible (processor.getAnalysisVisible());
    const auto mode = processor.getMonitorMode();
    const bool audition = mode != SynthCatProcessor::MonitorMode::Stereo || processor.monitorIsActive();
    monitorSelector.setSelectedId (1+static_cast<int> (mode), juce::dontSendNotification);
    monitorSelector.setEnabled (!bypassButton.getToggleState() && processor.getTotalNumInputChannels() == 2);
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
    l.footer = area.removeFromBottom (48);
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

    // Build provenance is derived at configure time, not hardcoded to a past commit.
    auto buildArea = l.header.withTrimmedLeft (logoArea.getRight()+272-l.header.getX()).withTrimmedRight (120).reduced (8, 0);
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

void SynthCatEditor::resized()
{
    const auto l = computeLayout();

    auto header = l.header;
    bypassButton.setBounds (header.removeFromRight (110).reduced (10, header.getHeight() / 4));
    auto footer = l.footer.reduced (20, 0);
    auto nav = footer.removeFromTop(24);
    if (multibandPanel) {multibandViewButton.setBounds(nav.removeFromRight(108).reduced(0,2));nav.removeFromRight(8);}
    limiterViewButton.setBounds (nav.removeFromRight (100).reduced (0, 2));
    nav.removeFromRight (8);
    transientViewButton.setBounds (nav.removeFromRight (100).reduced (0, 2));
    nav.removeFromRight (8);
    compressorViewButton.setBounds (nav.removeFromRight (112).reduced (0, 2));
    nav.removeFromRight (8);
    saturationViewButton.setBounds (nav.removeFromRight (110).reduced (0, 2));
    nav.removeFromRight (8);
    analysisViewButton.setBounds (nav.removeFromRight (120).reduced (0, 2));
    nav.removeFromRight (8);
    signalChainViewButton.setBounds (nav.removeFromRight (112).reduced (0, 2));
    footer.removeFromRight (8);
    monitorSelector.setBounds (footer.removeFromRight (122).reduced (0, 1));
    footer.removeFromRight (8);
    latencyLabel.setBounds (footer.removeFromLeft (210));
    monitorWarning.setBounds (footer);

    auto left = l.left.reduced (12);
    const int meterWidth = juce::jlimit (28, 44, left.getWidth() / 7);
    inputMeter.setBounds  (left.removeFromLeft (meterWidth));
    outputMeter.setBounds (left.removeFromRight (meterWidth));
    left.reduce (8, 0);
    const int half = left.getHeight() / 2;
    inputKnob.setBounds  (left.removeFromTop (half).reduced (4));
    outputKnob.setBounds (left.reduced (4));

    loudnessPanel.setBounds (l.right);
    analysisPanel.setBounds (l.right);
    saturationPanel.setBounds (l.right);
    limiterPanel.setBounds (l.right);
    compressorPanel.setBounds (l.right);
    transientPanel.setBounds (l.right);
    if(multibandPanel)multibandPanel->setBounds(l.right);
    signalChainPanel.setBounds (l.right);
}
