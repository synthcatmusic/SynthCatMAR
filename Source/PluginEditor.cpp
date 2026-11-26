#include "PluginEditor.h"
#include "GUI/Theme/Colours.h"

#include <BinaryData.h>

namespace t = synthcat::theme;
namespace pid = synthcat::params::id;

SynthCatEditor::SynthCatEditor (SynthCatProcessor& p)
    : juce::AudioProcessorEditor (&p),
      processor (p),
      inputKnob  (p.apvts, pid::inputGain,  "INPUT GAIN",  "Gain applied before the processing chain (-24 to +24 dB). Double-click to reset."),
      outputKnob (p.apvts, pid::outputGain, "OUTPUT GAIN", "Gain applied after the processing chain (-24 to +24 dB). Double-click to reset."),
      inputMeter  (p.inputPeak,  "IN"),
      outputMeter (p.outputPeak, "OUT"),
      bypassAttachment (p.apvts, pid::globalBypass, bypassButton)
{
    setLookAndFeel (&lookAndFeel);

    logo = juce::ImageCache::getFromMemory (BinaryData::synthcat_logo_png, BinaryData::synthcat_logo_pngSize);

    bypassButton.setTooltip ("Global bypass. Crossfades to the unprocessed signal (20 ms) so it never clicks.");

    latencyLabel.setJustificationType (juce::Justification::centredLeft);
    latencyLabel.setFont (juce::Font (juce::FontOptions (11.0f)));
    latencyLabel.setTooltip ("Latency reported to the host, in samples and milliseconds.");

    for (juce::Component* c : { (juce::Component*) &inputKnob, (juce::Component*) &outputKnob,
                                (juce::Component*) &inputMeter, (juce::Component*) &outputMeter,
                                (juce::Component*) &bypassButton, (juce::Component*) &latencyLabel })
        addAndMakeVisible (c);

    setResizeLimits (560, 360, 1600, 1000);
    setResizable (true, true);
    setSize (720, 440);

    timerCallback();
    startTimerHz (4);
}

SynthCatEditor::~SynthCatEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SynthCatEditor::timerCallback()
{
    const int latency = processor.getLatencySamples();
    const double sr = processor.getSampleRate();
    const double ms = sr > 0.0 ? 1000.0 * latency / sr : 0.0;
    latencyLabel.setText ("LATENCY  " + juce::String (latency) + " smp  /  " + juce::String (ms, 2) + " ms",
                          juce::dontSendNotification);
}

void SynthCatEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (t::backgroundHi, 0.0f, 0.0f,
                                             t::background, 0.0f, (float) getHeight(), false));
    g.fillAll();

    auto area = getLocalBounds();
    const auto header = area.removeFromTop (juce::roundToInt (getHeight() * 0.14f));

    g.setColour (t::panel);
    g.fillRect (header);
    g.setColour (t::cyan.withAlpha (0.8f));
    g.fillRect (header.getX(), header.getBottom() - 2, header.getWidth(), 2);

    const auto logoArea = header.reduced (16, header.getHeight() / 5).withWidth (juce::roundToInt (header.getHeight() * 2.4f));
    g.drawImageWithin (logo, logoArea.getX(), logoArea.getY(), logoArea.getWidth(), logoArea.getHeight(),
                       juce::RectanglePlacement::xLeft | juce::RectanglePlacement::yMid);

    g.setColour (t::textDim);
    g.setFont (juce::Font (juce::FontOptions (juce::jlimit (11.0f, 18.0f, header.getHeight() * 0.28f))));
    g.drawText ("MASTERING TOOLKIT", logoArea.getRight() + 12, header.getY(), 260, header.getHeight(),
                juce::Justification::centredLeft);

    // central panel behind the controls
    auto body = area.reduced (16);
    body.removeFromBottom (24);
    g.setColour (t::panel);
    g.fillRoundedRectangle (body.toFloat(), 8.0f);
    g.setColour (t::panelEdge);
    g.drawRoundedRectangle (body.toFloat().reduced (0.5f), 8.0f, 1.0f);
}

void SynthCatEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (juce::roundToInt (getHeight() * 0.14f));

    bypassButton.setBounds (header.removeFromRight (110).reduced (10, header.getHeight() / 4));

    auto footer = area.removeFromBottom (24);
    latencyLabel.setBounds (footer.reduced (20, 0));

    auto body = area.reduced (16);
    body.removeFromBottom (0);
    body.reduce (14, 14);

    const int meterWidth = juce::jlimit (28, 56, body.getWidth() / 14);
    inputMeter.setBounds  (body.removeFromLeft (meterWidth));
    outputMeter.setBounds (body.removeFromRight (meterWidth));

    body.reduce (12, 0);
    const int half = body.getWidth() / 2;
    inputKnob.setBounds  (body.removeFromLeft (half).reduced (8));
    outputKnob.setBounds (body.reduced (8));
}
