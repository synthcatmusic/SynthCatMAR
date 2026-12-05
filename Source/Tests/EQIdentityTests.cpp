#include "PluginProcessor.h"
#include "SynthCatTest.h"
#include "DSP/EQ/EQHostControls.h"
#include "DSP/EQ/EQHostParameters.h"
#include <set>
#include <cstdint>

namespace {
class EQIdentityTests final : public synthcat::test::SynthCatTest {
public:
    EQIdentityTests() : SynthCatTest("Phase 8: factory identity and parameter compatibility") {}
    void runTest() override {
        using M = SynthCatProcessor::ExperimentalMultiband;
        constexpr M modes[] { M::disabled, M::minimumPhase, M::linearPhase, M::selectable };
        constexpr int baseCounts[] { 43, 83, 81, 85 };
        constexpr int extra[] { 0, 482, 823, 849 };
        namespace id=synthcat::params::id;
        constexpr const char* suffix[] { id::compressorScHpEnabled,id::compressorScHpHz,id::compressorScLpEnabled,id::compressorScLpHz,id::compressorAutoRelease,id::compressorLookahead,id::compressorStyle };
        constexpr int versions[] {14,14,14,14,15,16,17};
        constexpr int suffixSize=7;
        begin("All 16 processor layouts: unique text IDs and VST3 hashes, preserved prefix and appended compressor suffix");
        for (int m=0; m<4; ++m) {
            auto original=std::make_unique<SynthCatProcessor>(modes[m]);
            const auto& base=original->getParameters();
            expectEquals(base.size(),baseCounts[m]);
            for (int v=0; v<4; ++v) {
                auto p=std::make_unique<SynthCatProcessor>(modes[m],v==1,v==2,v==3);
                const auto& params=p->getParameters();
                expectEquals(params.size(),baseCounts[m]+extra[v]);
                std::set<juce::String> textIDs;
                std::set<std::uint32_t> hashIDs,maskedIDs;
                for (int i=0; i<params.size(); ++i) {
                    auto* q=dynamic_cast<juce::RangedAudioParameter*>(params[i]);
                    expect(q!=nullptr); if (!q) continue;
                    expect(q->paramID.isNotEmpty());
                    expect(textIDs.insert(q->paramID).second,"Duplicate parameter: "+q->paramID);
                    // JUCE 8.0.8 VST3ClientExtensions::convertJuceParameterId:
                    // String::hashCode, optionally masked to 31 bits.
                    const auto h=static_cast<std::uint32_t>(q->paramID.hashCode());
                    expect(hashIDs.insert(h).second,"VST3 hash collision: "+q->paramID);
                    expect(maskedIDs.insert(h&0x7fffffffu).second,"31-bit VST3 hash collision: "+q->paramID);
                    expect((h&0x7fffffffu)!=0x70727374u && (h&0x7fffffffu)!=0x62797073u, "Reserved VST3 ID: "+q->paramID);
                    const int prefixSize=baseCounts[m]-suffixSize;
                    const int suffixStart=prefixSize+extra[v];
                    if(i>=suffixStart&&i<suffixStart+suffixSize){
                        expectEquals(q->paramID,juce::String(suffix[i-suffixStart]));
                        expectEquals(q->getVersionHint(),versions[i-suffixStart]);
                    }
                    if (i<prefixSize || i>=suffixStart) {
                        const int baseIndex=i<prefixSize?i:i-extra[v];
                        if(baseIndex<0||baseIndex>=base.size()){expect(false,"Unexpected parameter index");continue;}
                        auto* old=dynamic_cast<juce::RangedAudioParameter*>(base[baseIndex]);
                        expect(old!=nullptr); if (!old) continue;
                        expect(q->paramID==old->paramID);
                        expectEquals(q->getVersionHint(),old->getVersionHint());
                        expectEquals(q->getDefaultValue(),old->getDefaultValue());
                        expectEquals(q->getNumSteps(),old->getNumSteps());
                        expect(q->isAutomatable()==old->isAutomatable());
                        expect(q->isAutomatable()==(q->paramID!=id::multibandLatencyPolicy&&q->paramID!=id::compressorLookahead));
                        const auto& a=q->getNormalisableRange();const auto& b=old->getNormalisableRange();
                        expect(a.start==b.start&&a.end==b.end&&a.interval==b.interval&&a.skew==b.skew&&a.symmetricSkew==b.symmetricSkew);
                    } else {
                        expect(q->paramID.startsWith("eq_"));
                        expect(q->isAutomatable()==(q->paramID=="eq_bypass"||(v==3&&q->paramID!="eq_latency_budget")));
                    }
                }
                expect(p->getBypassParameter()!=nullptr);
                expectEquals(p->getNumPrograms(),1);
            }
        }
    }
};
static EQIdentityTests instance;
}
