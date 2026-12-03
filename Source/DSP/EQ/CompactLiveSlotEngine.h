#pragma once
#include "CompactFractionalCut.h"
#include "OptimizedLiveSlotEngine.h"
namespace synthcat::eq {
using CompactSlotEngine=StaticSlotEngineT<CompactResonantCutSection>;
using CompactLiveSlotEngine=OptimizedLiveSlotEngineT<CompactSlotEngine>;
}
