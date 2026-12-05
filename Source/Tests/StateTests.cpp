#include <memory>
#include <limits>
#include <cmath>
#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "State/PluginState.h"
#include "SynthCatTest.h"
#include "TestModules.h"
#include "TestUtils.h"

namespace
{
    using namespace synthcat::test;
    namespace pid = synthcat::params::id;

    /** A processor with two extra free modules (x, y) between the anchored gain stages. */
    struct StateRig
    {
        SynthCatProcessor proc;

        explicit StateRig (bool prepare = true, bool withExtraModules = true)
        {
            if (withExtraModules)
            {
                proc.getChain().addModule ({ "x", "X", synthcat::dsp::Anchor::None, true }, std::make_unique<ScaleModule> (2.0f));
                proc.getChain().addModule ({ "y", "Y", synthcat::dsp::Anchor::None, true }, std::make_unique<OffsetModule> (0.3f));
            }
            proc.setRateAndBufferSizeDetails (48000.0, 512);
            if (prepare)
                proc.prepareToPlay (48000.0, 512);
        }

        float raw (const char* id) { return proc.apvts.getRawParameterValue (id)->load(); }

        void load (const juce::XmlElement& xml)
        {
            juce::MemoryBlock blob;
            juce::AudioProcessor::copyXmlToBinary (xml, blob);
            proc.setStateInformation (blob.getData(), (int) blob.getSize());
        }

        std::unique_ptr<juce::XmlElement> save()
        {
            juce::MemoryBlock blob;
            proc.getStateInformation (blob);
            return juce::AudioProcessor::getXmlFromBinary (blob.getData(), (int) blob.getSize());
        }
    };

    std::unique_ptr<juce::XmlElement> parseXml (const char* text) { return juce::XmlDocument::parse (text); }
}

class StateTests final : public synthcat::test::SynthCatTest
{
public:
    StateTests() : SynthCatTest ("Phase 2: parameters and versioned state") {}

    void runTest() override
    {
        testFrozenParameterIds();
        testVersion1StateLoads();
        testVersion2RoundTrip();
        testAnalysisSettings();
        testNewerVersionLoadsBestEffort();
        testInvalidOrderIsRepaired();
        testOrderRestoredWhilePlaying();
    }

private:
    void testFrozenParameterIds()
    {
        begin ("Parameter IDs, ranges, defaults and version hints are frozen");
        StateRig rig;
        auto& apvts = rig.proc.apvts;

        struct Expected { const char* id; bool isBool; float min, max, def; int versionHint; };
        const Expected frozen[] = {
            { pid::globalBypass,       true,   0.0f,   1.0f, 0.0f, 1 },      // 0.1.0
            { pid::inputGain,          false, -24.0f, 24.0f, 0.0f, 1 },
            { pid::outputGain,         false, -24.0f, 24.0f, 0.0f, 1 },
            { pid::meterOverThreshold, false,  -6.0f,  0.0f, 0.0f, 2 },      // 0.3.0
            { pid::meterAutoReset,     true,    0.0f,  1.0f, 0.0f, 2 },
            { pid::saturationBypass, true, 0, 1, 1, 3 },
            { pid::saturationModel, false, 0, 3, 0, 3 },
            { pid::saturationFactor, false, 0, 2, 0, 3 },
            { pid::saturationDrive, false, 0, 24, 0, 3 },
            { pid::saturationMix, false, 0, 100, 100, 3 },
            { pid::saturationCharacter, false, -100, 100, 0, 3 },
            { pid::saturationIntensity, false, 0, 100, 100, 3 },
            { pid::saturationOutput, false, -24, 12, 0, 3 },
            { pid::saturationAutoGain, true, 0, 1, 0, 3 },
            { pid::limiterBypass, true, 0, 1, 1, 4 },
            { pid::limiterDrive, false, 0, 24, 0, 4 },
            { pid::limiterOutputTrim, false, -24, 0, 0, 4 },
            { pid::limiterCeiling, false, -24, 0, -1, 4 },
            { pid::limiterRelease, false, 5, 2000, 150, 4 },
            { pid::limiterStereoLink, false, 0, 100, 100, 4 },
            { pid::limiterLookahead, false, 0, 20, 5, 4 },
            { pid::compressorBypass, true, 0.0f, 1.0f, 1.0f, 5 },
            { pid::compressorThreshold, false, -80.0f, 0.0f, -18.0f, 5 },
            { pid::compressorRatio, false, 1.0f, 40.0f, 2.0f, 5 },
            { pid::compressorKnee, false, 0.0f, 24.0f, 6.0f, 5 },
            { pid::compressorAttack, false, 0.01f, 1000.0f, 10.0f, 5 },
            { pid::compressorRelease, false, 1.0f, 5000.0f, 100.0f, 5 },
            { pid::compressorMakeup, false, -24.0f, 24.0f, 0.0f, 5 },
            { pid::compressorMix, false, 0.0f, 100.0f, 100.0f, 5 },
            { pid::compressorStereoLink, false, 0.0f, 100.0f, 100.0f, 5 },
            { pid::compressorDetector, false, 0.0f, 1.0f, 0.0f, 5 },
            { pid::transientBypass, true, 0, 1, 1, 6 },
            { pid::transientAttack, false, -12, 12, 0, 6 },
            { pid::transientSustain, false, -12, 12, 0, 6 },
            { pid::transientMix, false, 0, 100, 100, 6 },
            { pid::compressorDetectorSource, false, 0, 2, 0, 8 },
            { pid::compressorScHpEnabled, true, 0, 1, 0, 14 },
            { pid::compressorScHpHz, false, 10, 20000, 80, 14 },
            { pid::compressorScLpEnabled, true, 0, 1, 0, 14 },
            { pid::compressorScLpHz, false, 10, 20000, 12000, 14 },
            { pid::compressorAutoRelease, true, 0, 1, 0, 15 },
            { pid::compressorLookahead, false, 0, 20, 0, 16 },
            { pid::compressorStyle, false, 0, 4, 0, 17 },
        };

        for (auto& e : frozen)
        {
            auto* p = apvts.getParameter (e.id);
            expect (p != nullptr, juce::String ("missing parameter ") + e.id);
            if (p == nullptr) continue;

            if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (p))
                expect (withId->paramID == juce::String (e.id), juce::String ("paramID mismatch for ") + e.id);

            const auto& range = apvts.getParameterRange (e.id);
            expectWithinAbsoluteError (range.start, e.min, 1.0e-6f, juce::String (e.id) + " min");
            expectWithinAbsoluteError (range.end,   e.max, 1.0e-6f, juce::String (e.id) + " max");
            // Release has a skewed continuous range but a discrete 1 ms host
            // interval. The parameter conversion includes snapToLegalValue;
            // the bare range conversion does not. Keep exact legal defaults.
            if (juce::String (e.id) == pid::limiterRelease)
            {
                expectEquals (range.interval, 1.f, "release step");
                expectEquals (range.skew, .35f, "release skew");
                expectEquals (p->convertFrom0to1 (p->getDefaultValue()), e.def, "release legal default");
                // JUCE 8.0.8 ParameterAdapter deliberately initializes its
                // raw atomic using the unsnapped NormalisableRange conversion
                // for legacy compatibility. Subsequent notifications snap.
                // Accept only the two values supported by that lifecycle,
                // and independently bound the initial round-off error.
                const float raw = rig.raw (e.id);
                const float unsnapped = range.convertFrom0to1 (p->getDefaultValue());
                const auto detail = juce::String ("release initial raw: ") + juce::String (static_cast<double> (raw), 9)
                                  + ", continuous default: " + juce::String (static_cast<double> (unsnapped), 9);
                expect (std::isfinite (raw) && (raw == unsnapped || raw == e.def), detail);
                expectWithinAbsoluteError (raw, e.def,
                    4.f * std::numeric_limits<float>::epsilon() * std::abs (e.def), detail);
                expectEquals (range.snapToLegalValue (raw), e.def, "release initial raw snaps to legal default");
                p->setValueNotifyingHost (p->convertTo0to1 (151.f));
                expectEquals (rig.raw (e.id), 151.f, "release notified value");
                p->setValueNotifyingHost (p->convertTo0to1 (e.def));
                expectEquals (rig.raw (e.id), e.def, "release notified default is exact");
                for (int ms = 5; ms <= 2000; ++ms)
                    expectEquals (p->convertFrom0to1 (p->convertTo0to1 (static_cast<float> (ms))),
                                  static_cast<float> (ms), "release discrete round trip");
            }
            else if (juce::String(e.id)==pid::compressorScHpHz || juce::String(e.id)==pid::compressorScLpHz)
            {
                // A 1 Hz legal value is not always exactly representable after
                // a float normalised round trip (e.g. 12000 -> 11999.999).
                expectEquals(range.interval,1.f,"SC cutoff step");
                expectEquals(p->convertFrom0to1(p->getDefaultValue()),e.def,"SC legal default");
                const float unsnapped=range.convertFrom0to1(p->getDefaultValue());
                const float raw=rig.raw(e.id);
                expect(std::isfinite(raw)&&(raw==unsnapped||raw==e.def),"SC initial raw default");
                expectWithinAbsoluteError(raw,e.def,4.f*std::numeric_limits<float>::epsilon()*std::abs(e.def));
                expectEquals(range.snapToLegalValue(raw),e.def,"SC initial raw snaps to legal default");
                for(float hz:{10.f,80.f,200.f,1000.f,12000.f,20000.f})
                    expectEquals(p->convertFrom0to1(p->convertTo0to1(hz)),hz,"SC discrete round trip");
            }
            else if (e.versionHint == 5)
            {
                // Check legal snapped defaults separately from initial raw float rounding.
                expectEquals (p->convertFrom0to1 (p->getDefaultValue()), range.snapToLegalValue (e.def));
                expectWithinAbsoluteError (range.snapToLegalValue (e.def), e.def, 1.0e-5f);
            }
            else
                expectWithinAbsoluteError (range.convertFrom0to1 (p->getDefaultValue()), e.def, 1.0e-6f, juce::String (e.id) + " default");
            expect ((dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) == e.isBool, juce::String (e.id) + " type");
            expectEquals (dynamic_cast<juce::AudioProcessorParameterWithID*> (p)->getVersionHint(), e.versionHint, juce::String (e.id) + " version hint");
        }
        expect (rig.proc.getBypassParameter() == apvts.getParameter (pid::globalBypass), "host bypass parameter");
        expectEquals (synthcat::state::kCurrentVersion, 3);
    }

    void testVersion1StateLoads()
    {
        begin ("State written by plugin 0.1.0 (version 1, no CHAIN node) still loads");
        auto xml = parseXml ("<SYNTHCAT_STATE stateVersion=\"1\">"
                             "<PARAM id=\"input_gain\" value=\"3.5\"/>"
                             "<PARAM id=\"output_gain\" value=\"-7.2\"/>"
                             "<PARAM id=\"global_bypass\" value=\"1\"/>"
                             "</SYNTHCAT_STATE>");
        expect (xml != nullptr);

        StateRig rig (false);
        rig.load (*xml);
        rig.proc.prepareToPlay (48000.0, 512);
        expectWithinAbsoluteError (rig.raw (pid::inputGain), 3.5f, 1.0e-4f);
        expectWithinAbsoluteError (rig.raw (pid::outputGain), -7.2f, 1.0e-4f);
        expect (rig.raw (pid::globalBypass) >= 0.5f);
        expect (rig.proc.getChain().getRequestedOrder() == juce::StringArray { "input_gain", "saturation", "compressor", "transient_shaper", "x", "y", "output_gain", "limiter" },
                "missing CHAIN node must leave the default order");

        // Exactly what 0.1.0 wrote: the APVTS tree with stateVersion = 1.
        StateRig fresh;
        fresh.proc.apvts.getParameter (pid::inputGain)->setValueNotifyingHost (fresh.proc.apvts.getParameter (pid::inputGain)->convertTo0to1 (9.0f));
        auto legacy = fresh.proc.apvts.copyState();
        legacy.setProperty ("stateVersion", 1, nullptr);
        auto legacyXml = legacy.createXml();
        expect (legacyXml != nullptr);

        StateRig target (false);
        target.load (*legacyXml);
        expectWithinAbsoluteError (target.raw (pid::inputGain), 9.0f, 1.0e-4f);
    }

    void testVersion2RoundTrip()
    {
        begin ("Current state round-trips parameters and module order");
        StateRig a;
        a.proc.apvts.getParameter (pid::inputGain)->setValueNotifyingHost (a.proc.apvts.getParameter (pid::inputGain)->convertTo0to1 (-4.5f));
        expect (a.proc.getChain().requestOrder ({ "input_gain", "y", "x", "saturation", "compressor", "transient_shaper", "output_gain", "limiter" }));

        auto xml = a.save();
        expect (xml != nullptr);
        if (xml == nullptr) return;

        expectEquals (xml->getIntAttribute ("stateVersion"), 3);
        auto* chain = xml->getChildByName ("CHAIN");
        expect (chain != nullptr, "CHAIN node missing");
        if (chain != nullptr)
            expectEquals (chain->getStringAttribute ("order"), juce::String ("input_gain,y,x,saturation,compressor,transient_shaper,output_gain,limiter"));

        StateRig b (false);
        b.load (*xml);
        b.proc.prepareToPlay (48000.0, 512);
        expectWithinAbsoluteError (b.raw (pid::inputGain), -4.5f, 1.0e-4f);
        expect (b.proc.getChain().getRequestedOrder() == juce::StringArray { "input_gain", "y", "x", "saturation", "compressor", "transient_shaper", "output_gain", "limiter" });
        expect (b.proc.getChain().getActiveOrder()    == juce::StringArray { "input_gain", "y", "x", "saturation", "compressor", "transient_shaper", "output_gain", "limiter" },
                "restore before prepare must adopt the order without a transition");
    }

    void testAnalysisSettings()
    {
        begin ("Analysis preferences round-trip and legacy/corrupt state defaults");
        StateRig rig (false);
        synthcat::state::AnalysisSettings settings;
        settings.fftSize = 16384; settings.window = 2; settings.smooth = true;
        settings.analysisVisible = true;
        settings.display.source = 2; settings.display.octave = 12; settings.display.zoom = 5;
        settings.display.hold = true; settings.display.trails = false; settings.display.scope = true;
        rig.proc.setAnalysisSettings (settings);
        rig.proc.setMonitorMode (SynthCatProcessor::MonitorMode::Side);
        auto xml = rig.save();
        expect (xml != nullptr);
        if (xml == nullptr) return;
        auto* node = xml->getChildByName ("ANALYSIS");
        expect (node != nullptr);
        if (node == nullptr) return;
        expect (!node->hasAttribute ("monitor") && !node->hasAttribute ("monitorMode"));
        rig.proc.setAnalysisSettings ({});
        rig.load (*xml);
        auto actual = rig.proc.getAnalysisSettings();
        expectEquals (actual.fftSize, 16384);
        expectEquals (actual.window, 2);
        expect (actual.smooth && actual.analysisVisible);
        expect (actual.display.pack() == settings.display.pack());
        expect (rig.proc.getMonitorMode() == SynthCatProcessor::MonitorMode::Stereo);
        auto parsed = synthcat::state::parse (*xml, "SYNTHCAT_STATE");
        expect (parsed.has_value() && !parsed->parameters.getChildWithName ("ANALYSIS").isValid());

        // Actual old v2 shape: no ANALYSIS node. Existing live preferences must reset.
        auto old = parseXml ("<SYNTHCAT_STATE stateVersion=\"2\"><CHAIN order=\"input_gain,x,y,output_gain\"/></SYNTHCAT_STATE>");
        rig.load (*old);
        actual = rig.proc.getAnalysisSettings();
        expectEquals (actual.fftSize, 4096);
        expectEquals (actual.window, 0);
        expect (!actual.smooth && !actual.analysisVisible && actual.display.pack() == synthcat::state::DisplayPreferences{}.pack());

        node->setAttribute ("fftSize", "3000");
        node->setAttribute ("window", "99");
        node->setAttribute ("smooth", "garbage");
        node->setAttribute ("trails", "2");
        node->setAttribute ("source", "3");
        node->setAttribute ("scope", "1");
        node->setAttribute ("octave", "999");
        node->setAttribute ("zoom", "0");
        rig.load (*xml);
        actual = rig.proc.getAnalysisSettings();
        expectEquals (actual.fftSize, 4096);
        expectEquals (actual.window, 0);
        expect (!actual.smooth && actual.display.trails && actual.display.scope);
        expectEquals (actual.display.source, 1);
        expectEquals (actual.display.octave, 1);
        expectEquals (actual.display.zoom, 1);
    }

    void testNewerVersionLoadsBestEffort()
    {
        begin ("State from a newer version loads what it understands and ignores the rest");
        auto xml = parseXml ("<SYNTHCAT_STATE stateVersion=\"99\" futureAttribute=\"hello\">"
                             "<PARAM id=\"input_gain\" value=\"6\"/>"
                             "<PARAM id=\"some_future_param\" value=\"0.5\"/>"
                             "<FUTURE_THING a=\"1\"><NESTED/></FUTURE_THING>"
                             "<CHAIN order=\"output_gain,zzz,y,x,y,input_gain\" extra=\"1\"/>"
                             "</SYNTHCAT_STATE>");
        expect (xml != nullptr);

        StateRig rig;
        rig.load (*xml);
        expectWithinAbsoluteError (rig.raw (pid::inputGain), 6.0f, 1.0e-4f);
        expect (rig.proc.getChain().getRequestedOrder() == juce::StringArray { "input_gain", "y", "x", "saturation", "compressor", "transient_shaper", "output_gain", "limiter" },
                "unknown id dropped, duplicate dropped, anchors restored");

        auto parsed = synthcat::state::parse (*xml, "SYNTHCAT_STATE");
        expect (parsed.has_value() && parsed->fromNewerVersion && ! parsed->migrated);
    }

    void testInvalidOrderIsRepaired()
    {
        begin ("Corrupt, empty and foreign state never crash and never leave an invalid order");
        StateRig rig;
        const char* orders[] = { "", ",,,", "x", "y,x,y,x,x", "output_gain,input_gain", "nonsense" };
        for (auto* o : orders)
        {
            juce::XmlElement xml ("SYNTHCAT_STATE");
            xml.setAttribute ("stateVersion", 2);
            auto* chain = xml.createNewChildElement ("CHAIN");
            chain->setAttribute ("order", o);
            rig.load (xml);

            const auto order = rig.proc.getChain().getRequestedOrder();
            expectEquals (order.size(), 8, juce::String ("order '") + o + "'");
            expect (order[0] == "input_gain" && order[6] == "output_gain" && order[7] == "limiter", juce::String ("anchors for '") + o + "'");
            expect (rig.proc.getChain().sanitiseOrder (order) == order, "result must be a fixed point of sanitise");
        }

        const auto validOrder = rig.proc.getChain().getRequestedOrder();
        const char garbage[] = "definitely not a state blob";
        rig.proc.setStateInformation (garbage, (int) sizeof (garbage));
        expect (rig.proc.getChain().getRequestedOrder() == validOrder, "garbage state must preserve order");
        rig.proc.setStateInformation (garbage, 0);
        expect (rig.proc.getChain().getRequestedOrder() == validOrder, "empty state must preserve order");
        juce::XmlElement foreign ("SOMETHING_ELSE");
        rig.load (foreign);
        expect (rig.proc.getChain().getRequestedOrder() == validOrder, "foreign state must preserve order");
        expectEquals (validOrder.size(), 8);
    }

    void testOrderRestoredWhilePlaying()
    {
        begin ("Restoring a state with a different order while audio runs transitions cleanly");
        StateRig rig;                                            // x = *2, y = +0.3
        auto buf = dc (2, 48000, 0.5f);
        juce::MidiBuffer midi;
        const auto run = [&] (int start, int num)
        {
            for (int pos = 0; pos < num; pos += 480)
            {
                juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, start + pos, juce::jmin (480, num - pos));
                rig.proc.processBlock (view, midi);
            }
        };

        run (0, 9600);
        expectWithinAbsoluteError (buf.getSample (0, 9599), 0.5f * 2.0f + 0.3f, 1.0e-5f);         // x -> y

        juce::XmlElement xml ("SYNTHCAT_STATE");
        xml.setAttribute ("stateVersion", 2);
        xml.createNewChildElement ("CHAIN")->setAttribute ("order", "input_gain,y,x,output_gain");
        rig.load (xml);

        run (9600, 38400);
        expectWithinAbsoluteError (buf.getSample (0, 47999), (0.5f + 0.3f) * 2.0f, 1.0e-5f);      // y -> x
        // The final bypass delay follows the offset probe. First 2264 samples
        // are silent; the offset-only interval is delayed by exactly 2264.
        constexpr int limiterDelay = 2264, totalLatency = 2376;
        expectEquals (buf.getMagnitude (0, 0, limiterDelay), 0.0f);
        expectWithinAbsoluteError (buf.getSample (0, limiterDelay), 0.3f, 1.0e-5f);
        expectWithinAbsoluteError (buf.getSample (0, totalLatency-1), 0.3f, 1.0e-5f);
        float minimum = buf.getSample (0, totalLatency);
        for (int i = totalLatency; i < buf.getNumSamples(); ++i) minimum = juce::jmin (minimum, buf.getSample (0, i));
        expect (minimum >= 0.5f - 1.0e-5f, "signal must never fall below aligned dry after startup");
        expect (maxStep (buf, 0, totalLatency+1) < 0.003f);
    }
};

static StateTests stateTests;
