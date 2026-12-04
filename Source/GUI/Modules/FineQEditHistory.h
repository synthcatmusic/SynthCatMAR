#pragma once
#include <cstddef>
#include <vector>
namespace synthcat::gui::fineq {
// Message-thread history. Store actual committed values, not proposed values.
// A discontinuity (host edit, untracked control or state restore) discards the
// timeline rather than replaying a stale full snapshot over newer settings.
enum class HistoryResult { applied, empty, stale, rejected };
template<class State,class Equal,std::size_t Capacity=64> class EditHistory {
    static_assert(Capacity>0);
    struct Entry {State before,after;};
public:
    EditHistory(){entries.reserve(Capacity);}
    void clear() noexcept {entries.clear();cursor=0;}
    bool canUndo() const noexcept {return cursor>0;}
    bool canRedo() const noexcept {return cursor<entries.size();}
    std::size_t size() const noexcept {return entries.size();}
    bool synchronize(const State& current){
        if(entries.empty())return true;
        const auto& expected=cursor?entries[cursor-1].after:entries.front().before;
        if(equal(expected,current))return true;
        clear();return false;
    }
    bool record(const State& before,const State& after){
        synchronize(before);
        if(equal(before,after))return false;
        entries.resize(cursor);
        if(entries.size()==Capacity){entries.erase(entries.begin());--cursor;}
        entries.push_back({before,after});++cursor;return true;
    }
    template<class Apply> HistoryResult replay(bool redo,const State& current,Apply&& apply){
        if(!synchronize(current))return HistoryResult::stale;
        if(redo?!canRedo():!canUndo())return HistoryResult::empty;
        const auto& entry=entries[redo?cursor:cursor-1];
        if(!apply(redo?entry.after:entry.before,current))return HistoryResult::rejected;
        if(redo)++cursor;else --cursor;
        return HistoryResult::applied;
    }
private:
    std::vector<Entry> entries;
    std::size_t cursor=0;
    Equal equal{};
};
}
