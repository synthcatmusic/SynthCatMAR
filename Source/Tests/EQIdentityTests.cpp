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
        constexpr int baseCounts[] { 36, 76, 74, 78 };
        constexpr int extra[] { 0, 482, 823, 848 };
        begin("All 16 processor layouts: unique text IDs and VST3 hashes, preserved prefix");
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
                    if (i<base.size()) {
                        auto* old=dynamic_cast<juce::RangedAudioParameter*>(base[i]);
                        expect(old!=nullptr); if (!old) continue;
                        expect(q->paramID==old->paramID);
                        expectEquals(q->getVersionHint(),old->getVersionHint());
                        expectEquals(q->getDefaultValue(),old->getDefaultValue());
                        expectEquals(q->getNumSteps(),old->getNumSteps());
                        expect(q->isAutomatable()==old->isAutomatable());
                        const auto& a=q->getNormalisableRange();const auto& b=old->getNormalisableRange();
                        expect(a.start==b.start&&a.end==b.end&&a.interval==b.interval&&a.skew==b.skew&&a.symmetricSkew==b.symmetricSkew);
                    } else {
                        expect(q->paramID.startsWith("eq_"));
                        bool live=q->paramID=="eq_bypass";
                        if(v==3)for(unsigned b=0;b<synthcat::eq::slotCount;++b)
                            for(unsigned f:{synthcat::eq::hz,synthcat::eq::gain,synthcat::eq::q,synthcat::eq::threshold,synthcat::eq::ratio,synthcat::eq::knee,synthcat::eq::attack,synthcat::eq::release,synthcat::eq::rms})
                                live|=q->paramID==synthcat::eq::bandParameterId(b,f);
                        expect(q->isAutomatable()==live);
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
