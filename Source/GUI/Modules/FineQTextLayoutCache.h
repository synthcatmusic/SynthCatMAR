#pragma once
#include "FineQExactCache.h"
#include <juce_graphics/juce_graphics.h>

namespace synthcat::gui::fineq {
// Same glyph layout and translated draw as JUCE 8.0.8 Graphics::drawText
// and drawFittedText (one line, default fitted options). Avoid global LRU
// lookups/copies on repeated draws. No bitmap or device-scale assumptions.
class TextLayoutCache {
    struct Key {
        juce::Font font{juce::FontOptions{}};
        juce::String text;
        float width=0.f,height=0.f;
        int justification=0;
        bool fitted=false;
        bool operator==(const Key& k) const {
            return font==k.font&&text==k.text&&width==k.width&&height==k.height&&
                justification==k.justification&&fitted==k.fitted;
        }
    };
public:
    // nullopt = clipped/empty (not a cache lookup).
    std::optional<bool> draw(juce::Graphics& g,const juce::String& text,
                             juce::Rectangle<float> area,juce::Justification align,bool fitted=false){
        if(text.isEmpty()||(fitted&&area.isEmpty())||
           !g.clipRegionIntersects(area.getSmallestIntegerContainer()))return {};
        const Key key{g.getCurrentFont(),text,area.getWidth(),area.getHeight(),align.getFlags(),fitted};
        const bool hit=cache.update(key,[&]{
            juce::GlyphArrangement result;
            if(fitted)result.addFittedText(key.font,text,0.f,0.f,key.width,key.height,align,1);
            else{
                result.addCurtailedLineOfText(key.font,text,0.f,0.f,key.width,true);
                result.justifyGlyphs(0,result.getNumGlyphs(),0.f,0.f,key.width,key.height,align);
            }
            return result;
        });
        cache.get().draw(g,juce::AffineTransform::translation(area.getX(),area.getY()));
        return hit;
    }
private:
    ExactRenderCache<Key,juce::GlyphArrangement> cache;
};
}
