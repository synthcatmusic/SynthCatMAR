#include <juce_core/juce_core.h>
#include <set>
#include <iostream>
#include <string>
int main(){std::set<std::string> ids;std::set<uint32_t> raw,positive;std::string line;unsigned n=0;while(std::getline(std::cin,line)){auto h=static_cast<uint32_t>(juce::String(line).hashCode()); auto pos=h&0x7fffffffu;if(!ids.insert(line).second||!raw.insert(h).second||!positive.insert(pos).second||pos==0x70727374u||pos==0x62797073u)return 1;++n;}std::cout<<n<<" unique strings and "<<raw.size()<<" raw / "<<positive.size()<<" masked JUCE hashes\n";return n==927?0:1;}
