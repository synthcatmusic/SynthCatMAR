#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace synthcat::dynamics {
// Fixed programme delay, no delay on the key. Single processing owner.
// Changing the delay is a prepare-time operation, never a live read-head jump.
class CompressorLookahead {
public:
    static constexpr int maxSamples=7680; // 20 ms at 384 kHz
    static int samplesFor(double fs,double ms) noexcept {
        if(!std::isfinite(fs)||fs<8000.||fs>384000.||!std::isfinite(ms)||ms<0.||ms>20.)return -1;
        return static_cast<int>(std::llround(fs*ms*.001));
    }
    bool prepare(int samples) noexcept {
        if(samples<0||samples>maxSamples)return false;
        delay=samples;reset();return true;
    }
    void reset() noexcept {
        std::fill_n(ring.begin(),delay,std::array<float,2>{});cursor=0;
    }
    int latencySamples() const noexcept {return delay;}
    std::array<float,2> process(float l,float r) noexcept {
        if(delay==0)return {l,r};
        const auto out=ring[static_cast<std::size_t>(cursor)];
        ring[static_cast<std::size_t>(cursor)]={l,r};
        if(++cursor==delay)cursor=0;
        return out;
    }
private:
    std::array<std::array<float,2>,maxSamples> ring{};
    int delay=0,cursor=0;
};
}
