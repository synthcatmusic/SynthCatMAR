#pragma once
#include "BlockResonantCut.h"
#include "OptimizedLiveSlotEngine.h"
namespace synthcat::eq {
using BlockSlotEngine=StaticSlotEngineT<BlockResonantCutSection>;
using BlockLiveSlotEngine=OptimizedLiveSlotEngineT<BlockSlotEngine,true>;
}
