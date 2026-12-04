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
using namespace Steinberg;
using namespace Steinberg::Vst;
void ck(bool b,const char* msg){if(!b){std::cerr<<msg<<'\n';std::exit(1);}}
int main(int argc,char** argv){ck(argc==2,"path");void* module=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);if(!module){std::cerr<<dlerror()<<'\n';return 1;}
auto entry=reinterpret_cast<bool(*)(void*)>(dlsym(module,"ModuleEntry"));auto exit=reinterpret_cast<bool(*)()>(dlsym(module,"ModuleExit"));auto factory=reinterpret_cast<IPluginFactory*(*)()>(dlsym(module,"GetPluginFactory"));ck(entry&&exit&&factory,"exports");ck(entry(module),"entry");auto* f=factory();ck(f,"factory");
IComponent* comp=nullptr;for(int32 i=0;i<f->countClasses();++i){PClassInfo info{};ck(f->getClassInfo(i,&info)==kResultOk,"class info");if(std::strcmp(info.category,kVstAudioEffectClass)==0)ck(f->createInstance(info.cid,INLINE_UID_OF(IComponent),reinterpret_cast<void**>(&comp))==kResultOk&&comp,"create comp");}
ck(comp&&comp->initialize(nullptr)==kResultOk,"component init");TUID cid;ck(comp->getControllerClassId(cid)==kResultOk,"controller class");IEditController* ctrl=nullptr;ck(f->createInstance(cid,INLINE_UID_OF(IEditController),reinterpret_cast<void**>(&ctrl))==kResultOk&&ctrl,"create controller");ck(ctrl->initialize(nullptr)==kResultOk,"controller init");
IConnectionPoint *a=nullptr,*b=nullptr;ck(comp->queryInterface(INLINE_UID_OF(IConnectionPoint),reinterpret_cast<void**>(&a))==kResultOk&&a,"component connection");ck(ctrl->queryInterface(INLINE_UID_OF(IConnectionPoint),reinterpret_cast<void**>(&b))==kResultOk&&b,"controller connection");ck(a->connect(b)==kResultOk,"connect comp");ck(b->connect(a)==kResultOk,"connect ctrl");
int live=0,all=ctrl->getParameterCount();std::set<ParamID> ids;std::cout<<"VST3 total "<<all<<'\n';for(int32 i=0;i<all;++i){ParameterInfo p{};ck(ctrl->getParameterInfo(i,p)==kResultOk,"parameter info");ck(ids.insert(p.id).second,"duplicate parameter");if(p.flags&ParameterInfo::kCanAutomate)++live;else{std::cout<<"nonautomatable: ";for(auto c:p.title){if(!c)break;std::cout<<char(c<128?c:'?');}std::cout<<" id="<<p.id<<" flags="<<p.flags<<'\n';}}
std::cout<<"VST3 automatable "<<live<<'/'<<all<<'\n';ck(all==926&&live==924,"unexpected parameter count");
b->disconnect(a);a->disconnect(b);b->release();a->release();ctrl->terminate();ctrl->release();comp->terminate();comp->release();f->release();ck(exit(),"exit");dlclose(module);std::cout<<"PASS\n";}
