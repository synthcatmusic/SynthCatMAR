#pragma once
#include "RoutedHybridSlotEngine.h"
#include "../Sidechain/SidechainHistory.h"
namespace synthcat::eq {
// History must have been captured for this chain segment; prefixLatency is the
// *active* sum of preceding module latencies, not the EQ's own group delay.
// This adapter is for double planar test/processing buffers; float host
// conversion and ModuleChain registration are deferred to native integration.
inline bool processHistorySegment(RoutedHybridSlotEngine& engine,double* l,double* r,
        unsigned n,const dsp::SidechainHistory& history,int prefixLatency,int offset=0) noexcept {
    if(!l||(engine.channels()==2&&(!r||l==r))||!engine.channels()||prefixLatency<0||
       prefixLatency>dsp::SidechainHistory::maxDelay||offset<0||offset>dsp::SidechainHistory::maxChunk||
       n>static_cast<unsigned>(dsp::SidechainHistory::maxChunk-offset))return false;
    using H=dsp::SidechainHistory;
    std::array<KeyPair,RoutedHybridSlotEngine::blockCap> keys{};
    for(unsigned i=0;i<n;){const unsigned k=std::min(n-i,RoutedHybridSlotEngine::blockCap);
        for(unsigned j=0;j<k;++j){const int pos=offset+static_cast<int>(i+j);
            auto p=history.read(H::Source::pre,prefixLatency,pos),e=history.read(H::Source::external,prefixLatency,pos);
            keys[j]={{p.left,p.right,p.channels},{e.left,e.right,e.channels}};
        }
        if(!engine.processBlock(l+i,engine.channels()==2?r+i:nullptr,k,keys.data()))return false;
        i+=k;
    }return true;
}
}
