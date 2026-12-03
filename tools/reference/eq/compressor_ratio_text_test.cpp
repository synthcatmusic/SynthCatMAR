#include "Source/State/RatioText.h"
#include <cmath>
#include <iostream>
#include <string>
int main()
{
    using namespace synthcat::params;
    int checks=0, failures=0;
    const auto check=[&](bool ok){++checks;if(!ok)++failures;};
    for(int n=100;n<=4000;++n){
        const float v=n/100.f;
        std::string expected=std::to_string(n/100);
        if(n%100){expected+='.';expected+=char('0'+n/10%10);if(n%10)expected+=char('0'+n%10);}
        expected+=":1";
        const auto text=compressorRatioText(v,0);
        check(text.toStdString()==expected);
        check(compressorRatioText(v,32)==text);
        check(std::abs(compressorRatioValue(text)-v)<.00001f);
        check(std::abs(compressorRatioValue(juce::String(v,2))-v)<.00001f);
        check(std::abs(compressorRatioValue("  "+text+"  ")-v)<.00001f);
        for(int max=1;max<=8;++max){auto shortText=compressorRatioText(v,max);check(shortText.length()<=max&&!shortText.endsWithChar(':')&&!shortText.endsWithChar('.'));if(text.length()<=max)check(shortText==text);}
    }
    std::cout<<checks<<" checks, "<<failures<<" failures\n";
    return failures?1:0;
}
