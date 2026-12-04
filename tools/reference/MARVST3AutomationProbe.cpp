#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <dlfcn.h>
#include <iostream>
#include <cstring>
#include <set>
#include <cstdlib>
#include <array>
#include <cmath>
#include <thread>
#include <chrono>
#include <vector>
#include "pluginterfaces/vst/ivstparameterchanges.h"
using namespace Steinberg;
using namespace Steinberg::Vst;
void ck(bool b,const char* msg){if(!b){std::cerr<<msg<<'\n';std::exit(1);}}
// Stack-owned, synchronous, single-point host queues for this probe.
struct Queue final:IParamValueQueue {
 ParamID id=0;ParamValue value=0.;
 tresult PLUGIN_API queryInterface(const TUID uid,void** out)override{*out=nullptr;if(FUnknownPrivate::iidEqual(uid,INLINE_UID_OF(IParamValueQueue))||FUnknownPrivate::iidEqual(uid,INLINE_UID_OF(FUnknown))){*out=static_cast<IParamValueQueue*>(this);return kResultOk;}return kNoInterface;}
 uint32 PLUGIN_API addRef()override{return 1;} uint32 PLUGIN_API release()override{return 1;}
 ParamID PLUGIN_API getParameterId()override{return id;}
 int32 PLUGIN_API getPointCount()override{return 1;}
 tresult PLUGIN_API getPoint(int32 i,int32& offset,ParamValue& v)override{if(i!=0)return kInvalidArgument;offset=0;v=value;return kResultOk;}
 tresult PLUGIN_API addPoint(int32,ParamValue,int32&)override{return kNotImplemented;}
};
struct Changes final:IParameterChanges {
 std::array<Queue,4> queues{};int32 count=0;
 void add(ParamID id,ParamValue value){ck(count<int32(queues.size()),"queue capacity");queues[count].id=id;queues[count++].value=value;}
 tresult PLUGIN_API queryInterface(const TUID uid,void** out)override{*out=nullptr;if(FUnknownPrivate::iidEqual(uid,INLINE_UID_OF(IParameterChanges))||FUnknownPrivate::iidEqual(uid,INLINE_UID_OF(FUnknown))){*out=static_cast<IParameterChanges*>(this);return kResultOk;}return kNoInterface;}
 uint32 PLUGIN_API addRef()override{return 1;} uint32 PLUGIN_API release()override{return 1;}
 int32 PLUGIN_API getParameterCount()override{return count;}
 IParamValueQueue* PLUGIN_API getParameterData(int32 i)override{return i>=0&&i<count?&queues[i]:nullptr;}
 IParamValueQueue* PLUGIN_API addParameterData(const ParamID&,int32&)override{return nullptr;}
};
int main(int argc,char** argv){ck(argc==2,"path");void* module=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);if(!module){std::cerr<<dlerror()<<'\n';return 1;}
auto entry=reinterpret_cast<bool(*)(void*)>(dlsym(module,"ModuleEntry"));auto exit=reinterpret_cast<bool(*)()>(dlsym(module,"ModuleExit"));auto factory=reinterpret_cast<IPluginFactory*(*)()>(dlsym(module,"GetPluginFactory"));ck(entry&&exit&&factory,"exports");ck(entry(module),"entry");auto* f=factory();ck(f,"factory");
IComponent* comp=nullptr;for(int32 i=0;i<f->countClasses();++i){PClassInfo info{};ck(f->getClassInfo(i,&info)==kResultOk,"class info");if(std::strcmp(info.category,kVstAudioEffectClass)==0)ck(f->createInstance(info.cid,INLINE_UID_OF(IComponent),reinterpret_cast<void**>(&comp))==kResultOk&&comp,"create comp");}
ck(comp&&comp->initialize(nullptr)==kResultOk,"component init");TUID cid;ck(comp->getControllerClassId(cid)==kResultOk,"controller class");IEditController* ctrl=nullptr;ck(f->createInstance(cid,INLINE_UID_OF(IEditController),reinterpret_cast<void**>(&ctrl))==kResultOk&&ctrl,"create controller");ck(ctrl->initialize(nullptr)==kResultOk,"controller init");
IConnectionPoint *a=nullptr,*b=nullptr;ck(comp->queryInterface(INLINE_UID_OF(IConnectionPoint),reinterpret_cast<void**>(&a))==kResultOk&&a,"component connection");ck(ctrl->queryInterface(INLINE_UID_OF(IConnectionPoint),reinterpret_cast<void**>(&b))==kResultOk&&b,"controller connection");ck(a->connect(b)==kResultOk,"connect comp");ck(b->connect(a)==kResultOk,"connect ctrl");
int live=0,all=ctrl->getParameterCount();std::set<ParamID> ids;std::cout<<"VST3 total "<<all<<'\n';for(int32 i=0;i<all;++i){ParameterInfo p{};ck(ctrl->getParameterInfo(i,p)==kResultOk,"parameter info");ck(ids.insert(p.id).second,"duplicate parameter");if(p.flags&ParameterInfo::kCanAutomate)++live;else{std::cout<<"nonautomatable: ";for(auto c:p.title){if(!c)break;std::cout<<char(c<128?c:'?');}std::cout<<" id="<<p.id<<" flags="<<p.flags<<'\n';}}
std::cout<<"VST3 automatable "<<live<<'/'<<all<<'\n';ck(all==927&&live==925,"unexpected parameter count");
auto find=[&](const char* title){for(int i=0;i<all;++i){ParameterInfo p{};ck(ctrl->getParameterInfo(i,p)==kResultOk,"parameter info");std::string t;for(auto c:p.title){if(!c)break;t+=char(c<128?c:'?');}if(t==title)return p.id;}std::cerr<<"Missing "<<title<<'\n';std::exit(1);};
const auto input=find("Input Gain"),output=find("Output Gain"),eqBypass=find("EQ Bypass"),enabled=find("EQ 1 Enabled"),gain=find("EQ 1 Gain"),autoGain=find("EQ Auto Gain");
IAudioProcessor* proc=nullptr;ck(comp->queryInterface(INLINE_UID_OF(IAudioProcessor),reinterpret_cast<void**>(&proc))==kResultOk&&proc,"processor interface");
const int ni=comp->getBusCount(kAudio,kInput),no=comp->getBusCount(kAudio,kOutput);ck(ni>=1&&no==1,"bus count");
std::vector<AudioBusBuffers> ins(ni),outs(no);std::vector<std::array<std::array<float,257>,2>> storage(ni+no);std::vector<std::array<float*,2>> ptrs(ni+no);
for(int d=0;d<2;++d){int n=d?no:ni;for(int i=0;i<n;++i){BusInfo info{};ck(comp->getBusInfo(kAudio,d?kOutput:kInput,i,info)==kResultOk,"bus info");ck(info.channelCount>=0&&info.channelCount<=2,"channels");ck(comp->activateBus(kAudio,d?kOutput:kInput,i,i==0)==kResultOk,"activate bus");auto idx=d?ni+i:i;auto& bus=d?outs[i]:ins[i];bus.numChannels=info.channelCount;for(int ch=0;ch<2;++ch)ptrs[idx][ch]=storage[idx][ch].data();bus.channelBuffers32=ptrs[idx].data();}}
ck(ins[0].numChannels==2&&outs[0].numChannels==2,"stereo");ProcessSetup setup{kRealtime,kSample32,257,48000.};ck(proc->setupProcessing(setup)==kResultOk,"setup");ck(comp->setActive(true)==kResultOk,"active");ck(proc->setProcessing(true)==kResultOk,"processing");const auto latency=proc->getLatencySamples();std::cout<<"latency "<<latency<<'\n';
ProcessData data;data.processMode=kRealtime;data.symbolicSampleSize=kSample32;data.numSamples=257;data.numInputs=ni;data.numOutputs=no;data.inputs=ins.data();data.outputs=outs.data();unsigned clock=0;
auto block=[&](Changes* changes){data.inputParameterChanges=changes;for(int j=0;j<257;++j){float x=.05f*std::sin(6.283185307179586*1000.*clock++/48000.);storage[0][0][j]=storage[0][1][j]=x;}for(auto& i:ins)i.silenceFlags=0;ck(proc->process(data)==kResultOk,"process");ck(proc->getLatencySamples()==latency,"PDC changed");double ss=0.;for(int j=0;j<257;++j){double x=storage[ni][0][j],y=storage[ni][1][j];ck(std::isfinite(x)&&std::isfinite(y)&&std::abs(x-y)<1e-6,"finite stereo output");ss+=x*x;}return ss;};
auto settle=[&](Changes* changes){block(changes);for(int i=0;i<300;++i){block(nullptr);if(i%8==0)std::this_thread::sleep_for(std::chrono::milliseconds(2));}double ss=0;for(int i=0;i<48;++i)ss+=block(nullptr);return std::sqrt(ss/(48*257));};
const auto base=settle(nullptr);ck(base>.03&&base<.04,"baseline level");
auto db=[&](double v){return 20.*std::log10(v/base);};
Changes ci;ci.add(input,.625);auto x=settle(&ci);std::cout<<"input +6 dB: "<<db(x)<<'\n';ck(std::abs(db(x)-6.)<.08,"input automation");
Changes co;co.add(output,.375);x=settle(&co);std::cout<<"output -6 dB: "<<db(x)<<'\n';ck(std::abs(db(x))<.08,"output automation");
Changes ce;ce.add(eqBypass,0.);ce.add(enabled,1.);ce.add(gain,.4);x=settle(&ce);std::cout<<"EQ Bell -6 dB: "<<db(x)<<'\n';ck(std::abs(db(x)+6.)<.12,"EQ structural automation");
Changes cg;cg.add(gain,.6);x=settle(&cg);std::cout<<"EQ Bell +6 dB: "<<db(x)<<'\n';ck(std::abs(db(x)-6.)<.12,"EQ continuous automation");
Changes ca;ca.add(autoGain,.25);x=settle(&ca);std::cout<<"EQ +6 / Auto Gain -6 dB: "<<db(x)<<'\n';ck(std::abs(db(x))<.12,"Auto Gain automation");
Changes cr;cr.add(autoGain,.5);x=settle(&cr);ck(std::abs(db(x)-6.)<.12,"Auto Gain reset automation");
Changes cb;cb.add(eqBypass,1.);cb.add(autoGain,.75);x=settle(&cb);ck(std::abs(db(x))<.12,"bypassed EQ compensation must be inaudible");
ck(proc->setProcessing(false)==kResultOk,"stop processing");ck(comp->setActive(false)==kResultOk,"deactivate");proc->release();
b->disconnect(a);a->disconnect(b);b->release();a->release();ctrl->terminate();ctrl->release();comp->terminate();comp->release();f->release();ck(exit(),"exit");dlclose(module);std::cout<<"PASS\n";}
