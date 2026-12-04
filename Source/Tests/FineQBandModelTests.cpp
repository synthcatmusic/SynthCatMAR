#include "SynthCatTest.h"
#include "GUI/Modules/FineQBandModel.h"
#include <limits>
namespace {
using namespace synthcat::gui::fineq;
namespace eq=synthcat::eq;
class FineQBandModelTests final : public synthcat::test::SynthCatTest {
public: FineQBandModelTests():SynthCatTest("Phase 8.11b1: FineQ band command foundation"){}
void runTest() override {
 begin("Context and modifier precedence");
 for(unsigned bits=0;bits<8;++bits){Modifiers m{bool(bits&1),bool(bits&2),bool(bits&4)};for(auto e:{Event::click,Event::doubleClick,Event::drag,Event::wheel,Event::rightClick}){expect(resolve(Context::text,e,m,true)==Action::none);expect(resolve(Context::outside,e,m,false)==Action::none);}}
 expect(resolve(Context::background,Event::click,{},true)==Action::deselect);
 expect(resolve(Context::background,Event::click,{false,true,true},false)==Action::createSpectral);
 expect(resolve(Context::node,Event::click,{false,true,true},true)==Action::cycleSlope);
 expect(resolve(Context::node,Event::click,{true,true,false},true)==Action::cycleShape);
 expect(resolve(Context::background,Event::drag,{},false)==Action::rectangle);
 begin("Stable slots, capacity and atomic proposed creation across supported rates");
 for(double rate:{44100.,48000.,88200.,96000.,176400.,192000.})for(unsigned ch:{1u,2u}){
    State s;s.spectral[0][eq::spEnabled]=1;s.global[eq::spectralEnabled]=1;const auto initial=s;Selection reserved;reserved.set(1);Edit edit;
    expect(proposeCreate(s,reserved,Mode::spectral,.5,.5,rate,ch,edit)==Result::ok);expect(edit.valid&&edit.after.nodeModes[edit.slot]==1.f);expect(sameState(s,initial));
    for(unsigned i=0;i<noSlot-1;++i){const auto slot=i==0?0:i+1;const auto result=proposeCreate(s,reserved,i%2?Mode::dynamic:Mode::stationary,.2+.6*i/(noSlot-1),.6,rate,ch,edit);expect(result==Result::ok);if(result!=Result::ok)break;expectEquals(int(edit.slot),int(slot));expect(sameState(s,edit.before));expect(commit(s,edit)==Result::ok);expect(occupied(s,slot));expect(commit(s,edit)==Result::stale);expect(s.spectral==initial.spectral&&s.global==initial.global);}
    expect(proposeCreate(s,reserved,Mode::stationary,.5,.5,rate,ch,edit)==Result::full);expectEquals(int(freeSlot(s)),1);s.base.bands[1][eq::gain]=3;expect(occupied(s,1));expectEquals(int(freeSlot(s)),int(noSlot));
 }
 begin("Failed proposals cannot commit; frequency selection and hit ties");
 State s;Edit ed;expect(proposeCreate(s,{},Mode::stationary,.5,.5,48000,2,ed)==Result::ok);const auto prior=s;
 expect(proposeCreate(s,{},Mode::stationary,std::numeric_limits<double>::quiet_NaN(),.5,48000,2,ed)==Result::invalid);expect(sameState(s,prior));expect(commit(s,ed)==Result::invalid);
 s.base.phase=2;expect(proposeCreate(s,{},Mode::dynamic,.5,.5,48000,2,ed)==Result::invalid);
 std::array<Node,eq::slotCount> n{};n[0]={2,10,10};n[1]={1,10,10};expectEquals(int(hitTest(n,10,10,5,2)),2);expectEquals(int(hitTest(n,10,10,5)),1);expectEquals(int(hitTest(n,50,50,5)),int(noSlot));
 s.base.bands[3][eq::enabled]=1;s.base.bands[3][eq::hz]=500;s.base.bands[7][eq::enabled]=1;s.base.bands[7][eq::hz]=2000;s.base.bands[12][eq::enabled]=1;s.base.bands[12][eq::hz]=1000;
 auto selected=rangeSelection(s,7,3);expect(selected.count()==3&&selected[3]&&selected[7]&&selected[12]);
 expect(suggestShape(.05,.9,Mode::stationary)==eq::SlotShape::lowCut);expect(suggestShape(.95,.9,Mode::dynamic)==eq::SlotShape::highShelf);
}
};static FineQBandModelTests instance;
}
