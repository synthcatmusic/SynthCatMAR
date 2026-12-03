#include "Source/State/ParameterCanonicalisation.h"
#include "Source/State/PluginState.h"
#include <iostream>
#include <cstdlib>
using namespace synthcat::state;
unsigned checks=0;
void check(bool ok,const char* why){++checks;if(!ok){std::cerr<<why<<'\n';std::exit(1);}}
int main(){
 std::vector<ParameterSpec> specs;for(int i=0;i<902;++i)specs.push_back({"p"+juce::String(i),-30,30,3});
 auto xml=juce::XmlDocument::parse("<SYNTHCAT_STATE stateVersion=\"4\"><CHAIN order=\"a,b\"/><CHAIN order=\"wrong\"/><ANALYSIS fftSize=\"4096\"/><ANALYSIS/><OTHER id=\"p0\" value=\"7\"/><PARAM id=\"p0\" value=\"-1.25e1\"/><PARAM id=\"p0\" value=\"22\"/><PARAM id=\"p1\" value=\"NaN\"/><PARAM id=\"p2\" value=\"1e100\"/><PARAM id=\"p3\" value=\"1,5\"/><PARAM id=\"p4\" value=\"1foo\"/><PARAM id=\"p5\" value=\"-1e100\"/><PARAM id=\"future\" value=\"77\"/><META extra=\"yes\"/></SYNTHCAT_STATE>");
 auto parsed=parse(*xml,"SYNTHCAT_STATE");check(parsed&&parsed->fromNewerVersion,"parse future");check(parsed->chainOrder==juce::StringArray{"a","b"},"first chain");auto tree=parsed->parameters;check(!tree.getChildWithName("CHAIN").isValid()&&!tree.getChildWithName("ANALYSIS").isValid(),"metadata removed");
 canonicaliseParameters(tree,specs);check(tree.getNumChildren()==904,"one per known plus unknown");
 const double expected[]{-12.5,3,30,3,3,-30};
 for(int i=0;i<902;++i){auto node=tree.getChildWithProperty("id",specs[i].id);check(node.hasType("PARAM"),"typed param");check(node.getProperty("value").isDouble(),"canonical numeric");check(double(node.getProperty("value"))==(i<6?expected[i]:3),"expected value");}
 check(tree.getChildWithProperty("id","future").getProperty("value").toString()=="77","future retained");check(tree.getChildWithName("META").isValid(),"metadata retained");
 auto save=serialise(tree,parsed->chainOrder,parsed->analysis);auto round=parse(*save,"SYNTHCAT_STATE");check(round.has_value(),"round trip");canonicaliseParameters(round->parameters,specs);check(tree.getNumChildren()==round->parameters.getNumChildren(),"round trip count");for(const auto& spec:specs)check(tree.getChildWithProperty("id",spec.id).getProperty("value")==round->parameters.getChildWithProperty("id",spec.id).getProperty("value"),"round trip numeric");
 std::cout<<"PASS checks="<<checks<<" parameters=902\n";
}
