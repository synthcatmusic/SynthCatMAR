#include <cmath>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>

#include "EbuCases.h"
#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "TestUtils.h"

namespace
{
    using namespace synthcat::test;
    namespace pid = synthcat::params::id;

    struct FakePlayHead final : juce::AudioPlayHead
    {
        bool playing = false;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setIsPlaying (playing);
            return p;
        }
    };

    struct Rig
    {
        SynthCatProcessor proc;
        explicit Rig (double sr = 48000.0)
        {
            proc.setRateAndBufferSizeDetails (sr, 480);
            proc.prepareToPlay (sr, 480);
        }

        void setParam (const char* id, float plainValue)
        {
            auto* p = proc.apvts.getParameter (id);
            p->setValueNotifyingHost (p->convertTo0to1 (plainValue));
        }

        void process (juce::AudioBuffer<float>& buf, int block = 480)
        {
            juce::MidiBuffer midi;
            for (int pos = 0; pos < buf.getNumSamples(); pos += block)
            {
                const int n = juce::jmin (block, buf.getNumSamples() - pos);
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), pos, n);
                proc.processBlock (view, midi);
            }
        }

        synthcat::dsp::MeterSnapshot snapshot()
        {
            synthcat::dsp::MeterSnapshot s;
            proc.getMetering().readSnapshot (s);
            return s;
        }
    };

    bool alignedExact (const juce::AudioBuffer<float>& in, const juce::AudioBuffer<float>& out)
    {
        for (int ch = 0; ch < in.getNumChannels(); ++ch)
            for (int i = 0; i < in.getNumSamples(); ++i)
                if (out.getSample (ch, i) != (i < 1656 ? 0.0f : in.getSample (ch, i-1656))) return false;
        return true;
    }

    juce::AudioBuffer<float> toneBuffer (double seconds, double peakDb, double fs = 48000.0, double freq = 1000.0)
    {
        auto a = ebu::makeAudio (fs);
        ebu::appendTone (a, seconds, peakDb, freq);
        juce::AudioBuffer<float> b (2, a.size());
        for (int i = 0; i < a.size(); ++i) { b.setSample (0, i, a.left[(size_t) i]); b.setSample (1, i, a.right[(size_t) i]); }
        return b;
    }
}

class MeteringProcessorTests final : public synthcat::test::SynthCatTest
{
public:
    MeteringProcessorTests() : SynthCatTest ("Phase 3: metering inside the plugin processor") {}

    void runTest() override
    {
        testMeasuresOutputWithoutChangingAudio();
        testMeterFollowsOutputGain();
        testOverThresholdParameter();
        testAutoResetOnPlay();
        testOlderStatesResetNewParameters();
    }

private:
    void testMeasuresOutputWithoutChangingAudio()
    {
        begin ("The processor measures its output and the audio stays bit-exact");
        Rig rig;
        auto buf = toneBuffer (8.0, -23.0);
        const auto original = buf;
        rig.process (buf);

        expect (alignedExact (original, buf), "audio must be untouched at unity gain");
        const auto s = rig.snapshot();
        expect (s.integratedValid && s.shortTermValid);
        expectWithinAbsoluteError (s.integratedLufs, -23.0f, 0.1f);
        expectWithinAbsoluteError (s.samplePeakHoldDb[0], -23.0f, 0.01f);
        expectEquals (rig.proc.getLatencySamples(), 1656);
    }

    void testMeterFollowsOutputGain()
    {
        begin ("Meters analyse what leaves the plugin: +6 dB output gain reads +6 LU");
        Rig rig;
        rig.setParam (pid::outputGain, 6.0f);
        auto buf = toneBuffer (8.0, -23.0);
        rig.process (buf);
        const auto s = rig.snapshot();
        expectWithinAbsoluteError (s.integratedLufs, -17.0f, 0.1f);
        expectWithinAbsoluteError (s.samplePeakHoldDb[0], -17.0f, 0.02f);
    }

    void testOverThresholdParameter()
    {
        begin ("meter_over_threshold changes what counts as an over (never the audio)");
        {
            Rig rig;                                                 // default 0.0 dB
            auto buf = toneBuffer (1.0, -2.0);
            rig.process (buf);
            expectEquals ((int) rig.snapshot().clippedSamples[0], 0);
        }
        {
            Rig rig;
            rig.setParam (pid::meterOverThreshold, -3.0f);
            auto buf = toneBuffer (1.0, -2.0);
            const auto original = buf;
            rig.process (buf);
            expect (rig.snapshot().clippedSamples[0] > 0);
            expectWithinAbsoluteError (rig.snapshot().overThresholdDb, -3.0f, 1.0e-4f);
            expect (alignedExact (original, buf));
        }
    }

    void testAutoResetOnPlay()
    {
        begin ("Auto-reset on play: measurement restarts when the host starts playback (and only then)");
        FakePlayHead host;
        {
            Rig rig;
            rig.proc.setPlayHead (&host);
            rig.setParam (pid::meterAutoReset, 1.0f);

            host.playing = false;
            auto a = toneBuffer (3.0, -23.0);
            rig.process (a);
            expectWithinAbsoluteError ((float) rig.snapshot().elapsedSeconds, 3.0f, 0.02f);

            host.playing = true;                                     // transport starts -> reset
            auto b = toneBuffer (1.0, -23.0);
            rig.process (b);
            expectWithinAbsoluteError ((float) rig.snapshot().elapsedSeconds, 1.0f, 0.05f);

            auto c = toneBuffer (1.0, -23.0);                        // still playing -> keeps accumulating
            rig.process (c);
            expectWithinAbsoluteError ((float) rig.snapshot().elapsedSeconds, 2.0f, 0.05f);

            host.playing = false;
            auto d = toneBuffer (0.5, -23.0);
            rig.process (d);
            host.playing = true;                                     // second start -> reset again
            auto e = toneBuffer (0.5, -23.0);
            rig.process (e);
            expectWithinAbsoluteError ((float) rig.snapshot().elapsedSeconds, 0.5f, 0.05f);
            rig.proc.setPlayHead (nullptr);
        }
        {
            Rig rig;                                                 // auto-reset off (default): never resets by itself
            rig.proc.setPlayHead (&host);
            host.playing = false;
            auto a = toneBuffer (2.0, -23.0);
            rig.process (a);
            host.playing = true;
            auto b = toneBuffer (1.0, -23.0);
            rig.process (b);
            expectWithinAbsoluteError ((float) rig.snapshot().elapsedSeconds, 3.0f, 0.05f);
            rig.proc.setPlayHead (nullptr);
        }
    }

    void testOlderStatesResetNewParameters()
    {
        begin ("State from 0.1.0 / 0.2.0 (without metering parameters) loads and restores their defaults");
        Rig rig;
        rig.setParam (pid::meterOverThreshold, -3.0f);
        rig.setParam (pid::meterAutoReset, 1.0f);

        const auto load = [&] (const char* xmlText)
        {
            auto xml = juce::XmlDocument::parse (xmlText);
            expect (xml != nullptr);
            juce::MemoryBlock blob;
            juce::AudioProcessor::copyXmlToBinary (*xml, blob);
            rig.proc.setStateInformation (blob.getData(), (int) blob.getSize());
        };

        load ("<SYNTHCAT_STATE stateVersion=\"1\"><PARAM id=\"input_gain\" value=\"2\"/>"
              "<PARAM id=\"output_gain\" value=\"-1\"/><PARAM id=\"global_bypass\" value=\"0\"/></SYNTHCAT_STATE>");
        expectWithinAbsoluteError (rig.proc.apvts.getRawParameterValue (pid::meterOverThreshold)->load(), 0.0f, 1.0e-4f);
        expect (rig.proc.apvts.getRawParameterValue (pid::meterAutoReset)->load() < 0.5f);
        expectWithinAbsoluteError (rig.proc.apvts.getRawParameterValue (pid::inputGain)->load(), 2.0f, 1.0e-4f);

        rig.setParam (pid::meterOverThreshold, -4.0f);
        load ("<SYNTHCAT_STATE stateVersion=\"2\"><PARAM id=\"input_gain\" value=\"0\"/>"
              "<PARAM id=\"output_gain\" value=\"0\"/><PARAM id=\"global_bypass\" value=\"0\"/>"
              "<CHAIN order=\"input_gain,output_gain\"/></SYNTHCAT_STATE>");
        expectWithinAbsoluteError (rig.proc.apvts.getRawParameterValue (pid::meterOverThreshold)->load(), 0.0f, 1.0e-4f);

        // and a state that does contain them keeps them
        load ("<SYNTHCAT_STATE stateVersion=\"2\"><PARAM id=\"meter_over_threshold\" value=\"-2.5\"/>"
              "<PARAM id=\"meter_auto_reset\" value=\"1\"/><CHAIN order=\"input_gain,output_gain\"/></SYNTHCAT_STATE>");
        expectWithinAbsoluteError (rig.proc.apvts.getRawParameterValue (pid::meterOverThreshold)->load(), -2.5f, 1.0e-4f);
        expect (rig.proc.apvts.getRawParameterValue (pid::meterAutoReset)->load() >= 0.5f);
    }
};

static MeteringProcessorTests meteringProcessorTests;
