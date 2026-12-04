#include "Source/GUI/Modules/FineQSpectrumGrab.h"
#include "Source/GUI/Modules/EQSpectrumModel.h"
#include <cstdlib>
#include <iostream>
using namespace synthcat::gui::fineq;
unsigned checks=0;
void ck(bool b){++checks;if(!b){std::cerr<<"failed "<<checks<<'\n';std::abort();}}
int main(){
 constexpr std::size_t n=2049;
 for(double rate:{8000.,44100.,48000.,96000.,192000.,384000.}){
    const double bin=rate/4096.;std::array<double,n> power{};power.fill(1.e-12);
    ck(detectSpectrumPeaks(power,rate).count==0);
    for(std::size_t i=0;i<n;++i)power[i]=1.e-8*double(i+1);
    ck(detectSpectrumPeaks(power,rate).count==0);
    power.fill(1.e-12);
    // Gaussian in dB about a fractional bin, with an independent weaker tone.
    for(std::size_t i=0;i<n;++i){const double d=double(i)-64.25,e=double(i)-128.;power[i]=std::max({1.e-12,std::pow(10.,(-12.-8.*d*d)/10.),std::pow(10.,(-24.-8.*e*e)/10.)});}
    auto p=detectSpectrumPeaks(power,rate);ck(p.count==2);ck(std::abs(p.points[0].hz/bin-64.25)<1.e-9);ck(std::abs(p.points[1].hz/bin-128.)<1.e-9);
    ck(p.points[0].db>p.points[1].db&&p.points[0].prominence>=6.);
    power.fill(1.e-12);power[40]=power[41]=.01;p=detectSpectrumPeaks(power,rate);ck(p.count==1&&std::abs(p.points[0].hz/bin-40.5)<1.e-9);
    power.fill(1.e-6);power[40]=2.e-6;ck(detectSpectrumPeaks(power,rate).count==0);
    power.fill(1.e-12);power[40]=1.e-8;ck(detectSpectrumPeaks(power,rate).count==0);
    power.fill(1.e-12);power[1]=.9;power[2]=.8;ck(detectSpectrumPeaks(power,rate).count==0);
    power.fill(1.e-12);for(unsigned i=0;i<20;++i)power[4+i*8]=.5/(i+1.);p=detectSpectrumPeaks(power,rate);ck(p.count==12);
    for(std::size_t i=1;i<p.count;++i)ck(p.points[i].db<=p.points[i-1].db);
    power[100]=NAN;ck(detectSpectrumPeaks(power,rate).count==0);
    power[100]=-1.;ck(detectSpectrumPeaks(power,rate).count==0);
    ck(detectSpectrumPeaks(power,0.).count==0);
 }
 std::array<double,n> subsonic{};subsonic.fill(1.e-12);subsonic[4]=.5;
 ck(detectSpectrumPeaks(subsonic,8000.).count==0);
 // Real Hann-window FFT path: stereo antiphase must not cancel detection.
 for(double rate:{44100.,48000.,96000.}){
    synthcat::gui::EQSpectrumModel model;synthcat::eq::EQProgrammeFrame frame;
    frame.rate=rate;frame.channels=2;frame.epoch=1;frame.captureToken=3;frame.endSample=frame.size;
    constexpr double pi=3.14159265358979323846;
    for(unsigned c=0;c<2;++c)for(unsigned i=0;i<frame.size;++i){
        const double t=2.*pi*i/frame.size,sign=c?-1.:1.;
        frame.input[c][i]=float(sign*.4*std::sin(64.25*t));
        frame.output[c][i]=float(sign*.2*std::sin(256.4*t));
    }
    synthcat::gui::EQSpectrumResult r;ck(model.analyse(frame,r));
    ck(r.inputPeaks.count>0&&r.outputPeaks.count>0);
    ck(std::abs(r.inputPeaks.points[0].hz*frame.size/rate-64.25)<.2);
    ck(std::abs(r.outputPeaks.points[0].hz*frame.size/rate-256.4)<.2);
    ck(std::abs(r.inputPeaks.points[0].db+8.)<1.);
    ck(std::abs(r.outputPeaks.points[0].db+14.)<1.);
    ++frame.epoch;for(auto& x:frame.input)x.fill(0.f);for(auto& x:frame.output)x.fill(0.f);
    ck(model.analyse(frame,r));ck(!r.inputPeaks.count&&!r.outputPeaks.count);
 }
 std::cout<<checks<<" checks passed\n";
}
