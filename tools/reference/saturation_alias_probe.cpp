// Deterministic raw double stream for independent Python batch convolution.
// Linux x64 little-endian CI only; stdout binary, diagnostics to stderr.
#include "../../Source/DSP/Saturation/SaturationOversampling.h"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>

using namespace synthcat::dsp;
int main()
{
    static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559,
                  "IEEE 754 binary64 required");
    constexpr unsigned n=2048, warm=512;
    constexpr double pi=3.14159265358979323846;
    constexpr std::array<unsigned,6> rates{44100,48000,88200,96000,176400,192000};
    constexpr std::array<SaturationFactor,3> factors{SaturationFactor::x2,SaturationFactor::x4,SaturationFactor::x8};
    for(unsigned rate:rates)
        for(unsigned m=0;m<4;++m)
            for(auto factor:factors)
                for(unsigned hz:{997u,6000u,17000u,rate*45u/100u})
                    for(double amplitude:{.1,.5,2.})
                    {
                        const unsigned bin=(n*hz+rate/2u)/rate;
                        SaturationOversampling os(factor);
                        std::array<double,n> output{};
                        for(unsigned i=0;i<n+warm;++i)
                        {
                            const double phase=2*pi*bin*i/n;
                            const double y=os.processSample(amplitude*std::sin(phase),static_cast<SaturationModel>(m));
                            if(!std::isfinite(y)){std::cerr<<"Nonfinite sample\n";return 1;}
                            if(i>=warm)output[i-warm]=y;
                        }
                        std::cout.write(reinterpret_cast<const char*>(output.data()),sizeof(output));
                        if(!std::cout)return 2;
                    }
    return 0;
}
