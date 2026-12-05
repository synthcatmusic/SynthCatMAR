#pragma once
#include "CompressorTransferModel.h"
#include <array>
#include <cstdint>

namespace synthcat::gui {
// Message-thread only. Cache numerical samples separately from pixel geometry.
class CompressorCurveSamples {
public:
    static constexpr int count=161;
    void update(const CompressorTransferModel& model) noexcept {
        for(int i=0;i<count;++i)points[std::size_t(i)]=model.at(input(i));
        ++generation;
    }
    static double input(int i) noexcept {return -80.+.5*i;}
    const CompressorTransferModel::Point& at(int i) const noexcept {return points[std::size_t(i)];}
    std::uint64_t revision() const noexcept {return generation;}
private:
    std::array<CompressorTransferModel::Point,count> points{};
    std::uint64_t generation=0;
};
class CompressorSidechainPreview {
public:
    static constexpr int count=49;
    bool update(double fs,bool hp,bool lp,double highPassHz,double lowPassHz) noexcept {
        fs=std::isfinite(fs)&&fs>0.?std::clamp(fs,8000.,384000.):48000.;
        const auto cutoff=[fs](double hz,double fallback){return std::clamp(std::isfinite(hz)?hz:fallback,10.,fs*.45);};
        const std::array<double,5> next{fs,hp?1.:0.,lp?1.:0.,hp?cutoff(highPassHz,80.):0.,lp?cutoff(lowPassHz,12000.):0.};
        if(next==key)return false;
        key=next;
        const auto warp=[fs](double f){
            constexpr double pi=3.14159265358979323846;
            return std::tan(pi*f/fs);
        };
        const double h=hp?warp(key[3]):0.,l=lp?warp(key[4]):1.;
        for(int i=0;i<count;++i){
            const double f=10.*std::pow(std::min(20000.,fs*.45)/10.,double(i)/(count-1));
            const double w=warp(f);
            const double db=(hp?10.*std::log10(1.+std::pow(h/w,4.)):0.)+(lp?10.*std::log10(1.+std::pow(w/l,4.)):0.);
            fractions[std::size_t(i)]=float(std::clamp(db/48.,0.,1.));
        }
        ++generation;return true;
    }
    float at(int i) const noexcept {return fractions[std::size_t(i)];}
    std::uint64_t revision() const noexcept {return generation;}
private:
    std::array<double,5> key{};
    std::array<float,count> fractions{};
    std::uint64_t generation=0;
};
} // namespace synthcat::gui
