#include "Source/DSP/Dynamics/CompressorLookahead.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
using synthcat::dynamics::CompressorLookahead;
namespace {
unsigned long long checks=0;
void ck(bool ok){++checks;if(!ok){std::cerr<<"FAIL "<<checks<<'\n';std::exit(1);}}
}
int main(){
    CompressorLookahead delay;
    ck(delay.latencySamples()==0);
    ck(std::signbit(delay.process(-0.f,0.f)[0]));
    ck(CompressorLookahead::samplesFor(0.,10.)==-1);
    ck(CompressorLookahead::samplesFor(48000.,-1.)==-1);
    ck(CompressorLookahead::samplesFor(48000.,21.)==-1);
    ck(CompressorLookahead::samplesFor(48000.,std::numeric_limits<double>::quiet_NaN())==-1);
    ck(CompressorLookahead::samplesFor(std::numeric_limits<double>::infinity(),10.)==-1);
    std::mt19937 rng(1701);
    for(double fs:{8000.,44100.,48000.,96000.,192000.,384000.})for(double ms:{0.,.1,1.,5.,10.,20.}){
        const int n=CompressorLookahead::samplesFor(fs,ms);
        ck(n>=0&&n<=CompressorLookahead::maxSamples);
        ck(std::abs(n-fs*ms*.001)<=.500000001);
        ck(delay.prepare(n));ck(delay.latencySamples()==n);
        constexpr int length=24000;
        std::vector<std::array<float,2>> input(length),output(length);
        for(auto& x:input)x={float(int(rng()%2001)-1000)/1000.f,float(int(rng()%2001)-1000)/1000.f};
        for(int i=0;i<length;++i){
            output[i]=delay.process(input[i][0],input[i][1]);
            ck(output[i]==(i<n?std::array<float,2>{}:input[i-n]));
        }
        // Arbitrary segmentation must not change delay, state or channel order.
        delay.reset();
        for(int i=0;i<length;){
            const int count=std::min(length-i,1+int(rng()%2048));
            for(int j=0;j<count;++j){const auto& x=input[i+j];ck(delay.process(x[0],x[1])==output[i+j]);}
            i+=count;
        }
        ck(!delay.prepare(-1));ck(!delay.prepare(CompressorLookahead::maxSamples+1));ck(delay.latencySamples()==n);
        delay.reset();
        for(int i=0;i<=n;++i){const auto out=delay.process(i==0?1.f:0.f,0.f);ck(out[0]==(i==n?1.f:0.f)&&out[1]==0.f);}
        // Reprepare shorter and longer delays must discard the previous stream.
        ck(delay.prepare(3));ck(delay.process(.5f,-.5f)==(std::array<float,2>{}));
        ck(delay.prepare(n));for(int i=0;i<n;++i)ck(delay.process(0.f,0.f)==(std::array<float,2>{}));
    }
    std::cout<<checks<<" checks passed\n";
}
