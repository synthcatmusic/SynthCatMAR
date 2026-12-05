#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "AllocationTracker.h"
#include "DSP/Dynamics/CompressorDetectorSource.h"
#include <cmath>
#include <memory>

class CompressorSidechainTests final : public synthcat::test::SynthCatTest
{
public:
    CompressorSidechainTests():SynthCatTest("Phase 8.0c1: compressor detector sources"){}
    void runTest() override
    {
        namespace id=synthcat::params::id;
        using S=synthcat::dsp::SidechainHistory::Sample;
        const auto set=[](SynthCatProcessor& p,const char* key,float value)
        {auto* a=p.apvts.getParameter(key);a->setValueNotifyingHost(a->convertTo0to1(value));};
        begin("Magnitude-domain source transition, endpoints, retarget and missing key");
        {
            synthcat::dynamics::CompressorDetectorSource blend;
            blend.prepare(48000,0);
            int reads=0;
            const auto pre=[&](){++reads;return S{-.5f,.5f,2};};
            const auto external=[&](){++reads;return S{.75f,-.75f,2};};
            auto key=blend.next(.5f,-.5f,2,pre,external);
            expectEquals(key[0],.5);expectEquals(key[1],-.5);expectEquals(reads,0);
            blend.setTarget(1);
            for(int i=0;i<960;++i)
            {
                key=blend.next(.5f,-.5f,2,pre,external);
                expectWithinAbsoluteError(key[0],.5,1e-14);
                expectWithinAbsoluteError(key[1],.5,1e-14);
            }
            blend.setTarget(2);
            for(int i=1;i<=480;++i)
            {
                key=blend.next(.5f,-.5f,2,pre,external);
                expectWithinAbsoluteError(key[0],.5+.25*i/960.,1e-14);
            }
            blend.setTarget(0);
            for(int i=1;i<=960;++i)
            {
                key=blend.next(.5f,.5f,2,pre,external);
                expectWithinAbsoluteError(key[0],.625-.125*i/960.,1e-14);
            }
            blend.reset(2);
            key=blend.next(.25f,.125f,2,pre,[](){return S{};});
            expectEquals(key[0],.25);expectEquals(key[1],.125);
            key=blend.next(.25f,.125f,2,pre,[](){return S{0,0,2};});
            expectEquals(key[0],0.);expectEquals(key[1],0.);
            key=blend.next(.25f,.25f,1,pre,[](){return S{.125f,-.75f,2};});
            expectEquals(key[0],.75);expectEquals(key[1],.75);
        }
        begin("Host external key controls programme only; silent and unavailable keys differ");
        for(int main:{1,2})for(int aux:{0,1,2})
        {
            auto p=std::make_unique<SynthCatProcessor>();
            auto layout=p->getBusesLayout();
            layout.inputBuses.set(0,main==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());
            layout.outputBuses.set(0,layout.inputBuses[0]);
            layout.inputBuses.set(1,aux==0?juce::AudioChannelSet::disabled():aux==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());
            expect(p->setBusesLayout(layout));
            set(*p,id::compressorBypass,0);set(*p,id::compressorThreshold,-20);set(*p,id::compressorRatio,4);
            set(*p,id::compressorKnee,0);set(*p,id::compressorAttack,1);set(*p,id::compressorRelease,5);
            set(*p,id::compressorDetectorSource,2);
            p->prepareToPlay(48000,5003);
            juce::MidiBuffer midi;juce::AudioBuffer<float> b(main+aux,5003);
            const auto run=[&](float programme,float key)
            {
                for(int block=0;block<5;++block)
                {
                    for(int ch=0;ch<main+aux;++ch)
                        juce::FloatVectorOperations::fill(b.getWritePointer(ch),ch<main?programme:key,5003);
                    p->processBlock(b,midi);
                }
                bool untouched=true;
                for(int ch=main;ch<main+aux;++ch)for(int i=0;i<5003;++i)untouched=untouched&&b.getSample(ch,i)==key;
                expect(untouched);
                return b.getSample(0,5002);
            };
            const float compressed=.0625f*std::pow(.1f/.5f,.75f);
            expectWithinAbsoluteError(run(.0625f,.5f),aux?compressed:.0625f,2e-6f);
            synthcat::dynamics::CompressorDetectorTelemetry::Snapshot keyLevels;
            expect(p->readCompressorDetectorTelemetry(keyLevels));
            const float keyDb=20.f*std::log10(aux?.5f:.0625f);
            expectWithinAbsoluteError(keyLevels.peakDb,keyDb,.006f);
            expectWithinAbsoluteError(keyLevels.rmsDb,keyDb,.02f);
            const auto sequence=keyLevels.sequence;
            expectWithinAbsoluteError(run(.0625f,0.f),.0625f,2e-6f);
            expect(p->readCompressorDetectorTelemetry(keyLevels)&&keyLevels.sequence!=sequence);
            expectWithinAbsoluteError(keyLevels.peakDb,aux?-240.f:20.f*std::log10(.0625f),.006f);
            expectEquals(run(0.f,.5f),0.f);
            set(*p,id::compressorDetectorSource,0);
            expectWithinAbsoluteError(run(.0625f,.5f),.0625f,2e-6f);
            expectEquals(p->getLatencySamples(),2376);
            p->releaseResources();
            expect(!p->readCompressorDetectorTelemetry(keyLevels)&&keyLevels.sequence==0);
        }
        begin("Lookahead advances actual internal, PRE and external keys");
        for(int source:{0,1,2})for(int nc:{1,2}){
            auto p=std::make_unique<SynthCatProcessor>();
            auto layout=p->getBusesLayout();
            layout.inputBuses.set(0,nc==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());
            layout.outputBuses.set(0,layout.inputBuses[0]);
            layout.inputBuses.set(1,juce::AudioChannelSet::stereo());expect(p->setBusesLayout(layout));
            set(*p,id::compressorBypass,0);set(*p,id::compressorThreshold,-24);set(*p,id::compressorRatio,4);
            set(*p,id::compressorKnee,0);set(*p,id::compressorAttack,5);set(*p,id::compressorRelease,100);
            set(*p,id::compressorDetectorSource,float(source));set(*p,id::compressorLookahead,10);
            p->setRateAndBufferSizeDetails(48000,5003);p->prepareToPlay(48000,5003);
            constexpr int delay=2376+480;
            expectEquals(p->getLatencySamples(),delay);
            juce::AudioBuffer<float> b(nc+2,5003);juce::MidiBuffer midi;
            for(int ch=0;ch<nc+2;++ch)juce::FloatVectorOperations::fill(b.getWritePointer(ch),.5f,5003);
            p->processBlock(b,midi);
            const double target=-.75*(20.*std::log10(.5)+24.);
            const float expected=float(.5*std::pow(10.,target*(1.-std::exp(-481./240.))/20.));
            expectEquals(b.getMagnitude(0,0,delay),0.f);
            expectWithinAbsoluteError(b.getSample(0,delay),expected,2e-6f);
            if(nc==2)expectWithinAbsoluteError(b.getSample(1,delay),expected,2e-6f);
            bool untouched=true;for(int ch=nc;ch<nc+2;++ch)for(int i=0;i<5003;++i)untouched&=b.getSample(ch,i)==.5f;
            expect(untouched);p->releaseResources();
        }
        begin("PRE ignores input gain, internal follows gain; legacy state and source recall");
        {
            auto p=std::make_unique<SynthCatProcessor>();
            set(*p,id::compressorBypass,0);set(*p,id::compressorThreshold,-20);set(*p,id::compressorRatio,4);
            set(*p,id::compressorKnee,0);set(*p,id::compressorAttack,1);set(*p,id::compressorRelease,5);
            set(*p,id::inputGain,12);set(*p,id::compressorDetectorSource,1);
            p->prepareToPlay(48000,5003);
            juce::AudioBuffer<float> b(2,5003);juce::MidiBuffer midi;
            const auto run=[&]()
            {
                for(int j=0;j<5;++j){for(int ch=0;ch<2;++ch)juce::FloatVectorOperations::fill(b.getWritePointer(ch),.0625f,5003);p->processBlock(b,midi);}
                return b.getSample(0,5002);
            };
            const float boosted=.0625f*std::pow(10.f,12.f/20.f);
            expectWithinAbsoluteError(run(),boosted,2e-6f);
            set(*p,id::compressorDetectorSource,0);
            expectWithinAbsoluteError(run(),boosted*std::pow(.1f/boosted,.75f),2e-6f);
            set(*p,id::compressorDetectorSource,2);
            juce::MemoryBlock state;p->getStateInformation(state);
            auto restored=std::make_unique<SynthCatProcessor>();
            restored->setStateInformation(state.getData(),int(state.getSize()));
            expectEquals(restored->apvts.getRawParameterValue(id::compressorDetectorSource)->load(),2.f);
            juce::XmlElement old("SYNTHCAT_STATE");old.setAttribute("stateVersion",3);
            juce::AudioProcessor::copyXmlToBinary(old,state);
            restored->setStateInformation(state.getData(),int(state.getSize()));
            expectEquals(restored->apvts.getRawParameterValue(id::compressorDetectorSource)->load(),0.f);
            p->releaseResources();
        }
        begin("High-pass and low-pass change only the key, for internal, PRE and external");
        for(int source:{0,1,2})for(int channels:{1,2}){
            auto p=std::make_unique<SynthCatProcessor>();
            auto layout=p->getBusesLayout();
            layout.inputBuses.set(0,channels==1?juce::AudioChannelSet::mono():juce::AudioChannelSet::stereo());
            layout.outputBuses.set(0,layout.inputBuses[0]);
            layout.inputBuses.set(1,juce::AudioChannelSet::stereo());
            expect(p->setBusesLayout(layout));
            set(*p,id::compressorBypass,0);set(*p,id::compressorThreshold,-30);set(*p,id::compressorRatio,4);
            set(*p,id::compressorKnee,0);set(*p,id::compressorAttack,1);set(*p,id::compressorRelease,5);
            set(*p,id::compressorDetectorSource,float(source));
            set(*p,id::compressorScHpHz,200);set(*p,id::compressorScLpHz,200);
            p->prepareToPlay(48000,480);juce::MidiBuffer midi;juce::AudioBuffer<float> audio(channels+2,480);
            auto run=[&](double hz){
                double power=0.;bool untouched=true;
                for(int block=0;block<80;++block){
                    for(int i=0;i<480;++i){
                        const float x=float(.5*std::sin(6.283185307179586*hz*(block*480+i)/48000.));
                        for(int ch=0;ch<channels;++ch)audio.setSample(ch,i,source==2?.125f:x);
                        audio.setSample(channels,i,x);audio.setSample(channels+1,i,-x);
                    }
                    p->processBlock(audio,midi);
                    for(int i=0;i<480;++i){
                        const float x=float(.5*std::sin(6.283185307179586*hz*(block*480+i)/48000.));
                        untouched=untouched&&audio.getSample(channels,i)==x&&audio.getSample(channels+1,i)==-x;
                        if(block>=60){const double y=audio.getSample(0,i);power+=y*y;}
                    }
                }
                expect(untouched);return power;
            };
            const auto lowDry=run(20.);set(*p,id::compressorScHpEnabled,1);
            const auto lowFiltered=run(20.);expect(lowFiltered>lowDry*2.);
            synthcat::dynamics::CompressorDetectorTelemetry::Snapshot levels;
            expect(p->readCompressorDetectorTelemetry(levels));expect(levels.peakDb< -35.f);
            set(*p,id::compressorScHpEnabled,0);
            const auto highDry=run(4000.);set(*p,id::compressorScLpEnabled,1);
            const auto highFiltered=run(4000.);expect(highFiltered>highDry*2.);
            expect(p->readCompressorDetectorTelemetry(levels));expect(levels.peakDb< -40.f);
            set(*p,id::compressorMix,0);
            const auto parallelDry=run(4000.);
            set(*p,id::compressorScLpEnabled,0);
            expectWithinAbsoluteError(run(4000.),parallelDry,1.e-6);
            expectEquals(p->getLatencySamples(),2376);p->releaseResources();
        }
        begin("External detector source automation and callback allocation");
        if(!synthcat::test::trackingAvailable()){skip("allocation tracking unavailable");return;}
        {
            auto p=std::make_unique<SynthCatProcessor>();
            auto layout=p->getBusesLayout();layout.inputBuses.set(1,juce::AudioChannelSet::stereo());
            expect(p->setBusesLayout(layout));set(*p,id::compressorBypass,0);
            p->prepareToPlay(48000,5003);juce::AudioBuffer<float> b(4,5003);juce::MidiBuffer midi;
            long allocations=0;bool finite=true,unchanged=true;
            for(int j=0;j<12;++j)
            {
                set(*p,id::compressorDetectorSource,float(j%3));
                set(*p,id::compressorScHpEnabled,float(j%2));set(*p,id::compressorScHpHz,80.f+float(j)*10.f);
                set(*p,id::compressorScLpEnabled,float((j+1)%2));set(*p,id::compressorScLpHz,12000.f-float(j)*500.f);
                for(int ch=0;ch<4;++ch)juce::FloatVectorOperations::fill(b.getWritePointer(ch),ch<2?.125f:.5f,5003);
                synthcat::test::ScopedAllocationCounter counter;
                p->processBlock(b,midi);allocations+=counter.finish();
                for(int i=0;i<5003;++i)
                {
                    finite=finite&&std::isfinite(b.getSample(0,i))&&std::isfinite(b.getSample(1,i));
                    unchanged=unchanged&&b.getSample(2,i)==.5f&&b.getSample(3,i)==.5f;
                }
            }
            expectEquals(allocations,0L);expect(finite);expect(unchanged);
            p->releaseResources();
        }
    }
};
static CompressorSidechainTests compressorSidechainTests;
