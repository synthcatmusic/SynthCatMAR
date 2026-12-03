#pragma once
#include "LinearPhaseDesign.h"
namespace synthcat::eq {
// Row-major stereo transfer matrix. Each active band left-multiplies the
// preceding response. One shared window is applied AFTER composition.
struct LinearMatrixFIR {
    double rate=0.; unsigned delay=0,channels=0;
    std::array<std::vector<double>,4> taps{};
};
inline bool designLinearMatrix(double fs,unsigned channels,const SlotConfiguration& cfg,
                               LinearResolution res,LinearMatrixFIR& out,LinearWindow window=LinearWindow::positive){
    const unsigned d=linearDelay(res);
    if(!d||static_cast<unsigned>(window)>1||(channels!=1&&channels!=2)||!std::isfinite(fs)||fs<8000.||fs>384000.)return false;
    std::array<bool,slotCount> seen{};std::array<LinearTarget,slotCount> targets{};
    bool active=false;
    for(auto id:cfg.order){if(id>=slotCount||seen[id])return false;seen[id]=true;}
    for(unsigned id=0;id<slotCount;++id){const auto& s=cfg.slots[id];
        if(channels==1&&s.enabled&&s.placement!=Placement::stereo&&s.placement!=Placement::left)return false;
        if(!targets[id].configure(fs,s))return false;
        active|=!targets[id].identity;
    }
    LinearMatrixFIR next;next.rate=fs;next.delay=d;next.channels=channels;
    for(unsigned o=0;o<channels;++o)for(unsigned i=0;i<channels;++i)next.taps[2*o+i].resize(2*d+1);
    if(!active){next.taps[0][d]=1.;if(channels==2)next.taps[3][d]=1.;out=std::move(next);return true;}
    const unsigned n=8*d;std::array<std::vector<std::complex<double>>,4> bins;
    for(unsigned o=0;o<channels;++o)for(unsigned i=0;i<channels;++i)bins[2*o+i].resize(n);
    for(unsigned k=0;k<=n/2;++k){std::array<double,4> m{1.,0.,0.,1.};
        for(auto id:cfg.order){if(targets[id].identity)continue;
            const double a=targets[id].magnitude(fs*k/n);if(!std::isfinite(a)||a<0.)return false;
            if(channels==1){m[0]*=a;continue;}
            switch(cfg.slots[id].placement){
            case Placement::stereo:for(auto& x:m)x*=a;break;
            case Placement::left:m[0]*=a;m[1]*=a;break;
            case Placement::right:m[2]*=a;m[3]*=a;break;
            case Placement::mid:case Placement::side:{const double u=.5*(1.+a),v=.5*(a-1.)*(cfg.slots[id].placement==Placement::mid?1.:-1.);
                const auto old=m;for(unsigned i=0;i<2;++i){m[i]=u*old[i]+v*old[2+i];m[2+i]=v*old[i]+u*old[2+i];}break;}
            }
        }
        for(unsigned o=0;o<channels;++o)for(unsigned i=0;i<channels;++i){const unsigned j=2*o+i;
            if(!std::isfinite(m[j])||std::abs(m[j])>1e100)return false;
            bins[j][k]=m[j];if(k&&k<n/2)bins[j][n-k]=m[j];}
    }
    for(unsigned o=0;o<channels;++o)for(unsigned i=0;i<channels;++i){const unsigned j=2*o+i;auto& b=bins[j];auto& h=next.taps[j];
        if(!linearFFT(b,true))return false;
        h[d]=b[0].real();if(!std::isfinite(h[d]))return false;
        for(unsigned k=1;k<=d;++k){const double v=.5*(b[k].real()+b[n-k].real())*linearWindowWeight(k,d,window);
            if(!std::isfinite(v))return false;
            h[d-k]=h[d+k]=v;
        }
    }
    out=std::move(next);return true;
}
}
