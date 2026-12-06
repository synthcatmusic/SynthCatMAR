#pragma once
#include <optional>
#include <utility>

namespace synthcat::gui::fineq {
// Single-entry, message-thread-only cache; keys describe exact inputs.
// A hit never runs the builder. Invalidation retains allocated value storage.
template<class Key,class Value> class ExactRenderCache {
public:
    template<class Builder> bool update(const Key& next,Builder&& build){
        if(key&&*key==next)return true;
        key.reset();
        value=std::forward<Builder>(build)();
        key=next;
        return false;
    }
    void invalidate() noexcept {key.reset();}
    const Value& get() const noexcept {return value;}
private:
    std::optional<Key> key;
    Value value{};
};
}
