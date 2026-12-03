#pragma once
#include <juce_core/juce_core.h>
#include <mutex>
#include <array>
namespace synthcat::eq {
// Factory IDs are append-only. User-local preferences, never APVTS or audio state.
class EQPresetFavourites {
public:
    explicit EQPresetFavourites(juce::File path): file(std::move(path)) {}
    static juce::File defaultFile(){return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("SynthCat").getChildFile("FineQ-favourites.json");}
    bool contains(int id) const noexcept {return ids.contains(id);}
    juce::Result reload(){juce::Array<int> next;auto r=read(next);if(r.wasOk())ids=std::move(next);return r;}
    juce::Result toggle(int id,int maximum){
        if(id<=0||id>maximum)return juce::Result::fail("Invalid factory preset ID");
        // Serialize read-modify-write across editors and processes. Do not wait on the message thread.
        static std::mutex mutex;std::unique_lock<std::mutex> local(mutex,std::try_to_lock);
        if(!local.owns_lock())return juce::Result::fail("Favourites busy; retry");
        juce::InterProcessLock lock("SynthCat-FineQ-favourites-v1");
        if(!lock.enter(0))return juce::Result::fail("Favourites busy; retry");
        struct Unlock{juce::InterProcessLock& lock;~Unlock(){lock.exit();}} unlock{lock};
        juce::Array<int> next;auto r=read(next);if(r.failed())return r;
        if(next.contains(id))next.removeAllInstancesOf(id);else next.add(id);
        next.sort();juce::Array<juce::var> values;for(auto n:next)values.add(n);
        auto doc=std::make_unique<juce::DynamicObject>();doc->setProperty("version",1);doc->setProperty("ids",juce::var(values));
        if(file.getParentDirectory().createDirectory().failed()||!file.replaceWithText(juce::JSON::toString(juce::var(doc.release()))))return juce::Result::fail("Could not save favourites");
        ids=std::move(next);return juce::Result::ok();
    }
private:
    juce::Result read(juce::Array<int>& out) const {
        if(!file.exists())return juce::Result::ok();
        if(!file.existsAsFile()||file.getSize()>65536)return juce::Result::fail("Invalid favourites file");
        juce::var parsed;auto r=juce::JSON::parse(file.loadFileAsString(),parsed);if(r.failed())return r;
        const auto* doc=parsed.getDynamicObject();if(!doc||!doc->getProperty("version").isInt()||int(doc->getProperty("version"))!=1)return juce::Result::fail("Unknown favourites format");
        const auto values=doc->getProperty("ids");const auto* array=values.getArray();if(!array||array->size()>4096)return juce::Result::fail("Invalid favourites list");
        for(const auto& v:*array){if(!v.isInt()||int(v)<=0)return juce::Result::fail("Invalid favourite ID");out.addIfNotAlreadyThere(int(v));}return juce::Result::ok();
    }
    juce::File file;juce::Array<int> ids;
};
}
