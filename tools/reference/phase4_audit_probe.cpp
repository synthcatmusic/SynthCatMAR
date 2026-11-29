// Standalone audit: no JUCE dependency. Compile with C++17 -O3.
#include "../../Source/DSP/Analysis/AnalysisCore.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <limits>

using namespace synthcat::dsp;
static double weight (AnalysisWindow w, double p)
{
    const double c = std::cos (p);
    switch (w)
    {
        case AnalysisWindow::Hann: return (1-c)*0.5;
        case AnalysisWindow::Hamming: return 0.54-0.46*c;
        case AnalysisWindow::BlackmanHarris: return 0.35875-0.48829*c+0.14128*(2*c*c-1)-0.01168*(4*c*c*c-3*c);
        case AnalysisWindow::Rectangular: return 1;
    }
    return 0;
}
int main()
{
    constexpr double pi = 3.1415926535897932384626433832795;
    SpectrumAnalysis fft;
    unsigned checks = 0, failures = 0;
    double maxError = 0;
    auto check = [&](bool ok) { ++checks; if (!ok) ++failures; };
    for (double fs : {44100.,48000.,88200.,96000.,176400.,192000.})
        for (unsigned n : {1024u,2048u,4096u,8192u,16384u,32768u})
            for (auto w : {AnalysisWindow::Hann,AnalysisWindow::Hamming,AnalysisWindow::BlackmanHarris,AnalysisWindow::Rectangular})
            {
                check (fft.prepare (n,fs,w));
                std::vector<float> x(n);
                for (unsigned i=0;i<n;++i)
                {
                    const double p=2*pi*i/n;
                    x[i]=static_cast<float>(0.12+0.25*std::cos(p+0.3)+0.13*std::sin(p*(n/16+0.37))+0.18*std::cos(p*(n/2-1)+0.7)+0.06*(i%2? -1:1));
                }
                check (fft.analyse(x.data(),n));
                for (unsigned k : {0u,1u,n/16,n/2-1,n/2})
                {
                    double sum=0,re=0,im=0;
                    for (unsigned i=0;i<n;++i)
                    {
                        const double p=2*pi*i/n, a=weight(w,p);
                        sum+=a; re+=a*x[i]*std::cos(p*k); im-=a*x[i]*std::sin(p*k);
                    }
                    const double ref=20*std::log10(std::max((k==0||k==n/2?1.:2.)*std::hypot(re,im)/sum,1e-8));
                    const double err=std::abs(fft.magnitudesDb()[k]-ref);
                    maxError=std::max(maxError,err); check(err<1e-6);
                }
                check (std::abs(fft.binHz(n/2)-fs/2)<1e-9);
            }
    std::cout << "DFT checks=" << checks << " failures=" << failures << " max_error_db=" << maxError << '\n';
    fft.prepare(1024,48000,AnalysisWindow::BlackmanHarris);
    std::vector<float> edge(1024);
    for(double phase : {0.,pi/2})
    {
        for(unsigned i=0;i<1024;++i) edge[i]=static_cast<float>(0.5*std::cos(2*pi*i/1024+phase));
        fft.analyse(edge.data(),edge.size());
        std::cout << "BH first bin phase=" << phase << " error_db=" << fft.magnitudesDb()[1]-20*std::log10(0.5) << '\n';
    }
    // Timing of four FFTs only, excludes capture, copying, averaging, drawing, meter and host.
    std::cout << "fft,us_per_four_transforms,core_percent_48k,core_percent_192k\n";
    volatile double sink=0;
    for(unsigned n : {1024u,2048u,4096u,8192u,16384u,32768u})
    {
        fft.prepare(n,48000);
        std::vector<float> x(n);
        for(unsigned i=0;i<n;++i) x[i]=static_cast<float>(0.5*std::sin(2*pi*997*i/48000));
        std::vector<double> times;
        for(int batch=0;batch<7;++batch)
        {
            auto start=std::chrono::steady_clock::now();
            for(int rep=0;rep<16;++rep) { for(int ch=0;ch<4;++ch) { fft.analyse(x.data(),n); sink+=fft.magnitudesDb()[n/16]; } }
            times.push_back(std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/16);
        }
        std::sort(times.begin(),times.end()); double us=times[3];
        std::cout << n << ',' << std::fixed << std::setprecision(3) << us << ',' << us*2*48000/n/10000 << ',' << us*2*192000/n/10000 << '\n';
    }
    return failures!=0;
}
