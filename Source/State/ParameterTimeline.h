#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

namespace synthcat::state {
enum class ParameterHistoryResult { applied, empty, stale, rejected };
// One snapshot per boundary. Allocate every slot before listeners are added;
// bounded copies at gesture boundaries, no allocation or shifting on wrap.
template<std::size_t Capacity=64> class ParameterTimeline {
    static_assert(Capacity>0);
public:
    using Snapshot=std::vector<float>;
    void initialise(std::size_t n){width=n;for(auto& s:slots)s.assign(n,0.f);clear();}
    void clear() noexcept {first=count=cursor=0;}
    bool canUndo()const noexcept{return cursor>0;}
    bool canRedo()const noexcept{return cursor<count;}
    std::size_t size()const noexcept{return count;}
    bool synchronize(const Snapshot& current) noexcept{
        if(current.size()!=width){clear();return false;}
        if(!count||current==at(cursor))return true;
        clear();return false;
    }
    bool record(const Snapshot& before,const Snapshot& after) noexcept{
        if(before.size()!=width||after.size()!=width||width==0){clear();return false;}
        synchronize(before);
        if(before==after)return false;
        count=cursor;
        if(!count)std::copy(before.begin(),before.end(),at(0).begin());
        if(count==Capacity){first=(first+1)%(Capacity+1);--count;--cursor;}
        std::copy(after.begin(),after.end(),at(count+1).begin());
        ++count;++cursor;return true;
    }
    template<class Apply> ParameterHistoryResult replay(bool redo,const Snapshot& current,Apply&& apply){
        using R=ParameterHistoryResult;
        if(!synchronize(current))return R::stale;
        if(redo?!canRedo():!canUndo())return R::empty;
        const auto next=redo?cursor+1:cursor-1;
        if(!apply(at(next),current))return R::rejected;
        cursor=next;return R::applied;
    }
private:
    Snapshot& at(std::size_t i) noexcept{return slots[(first+i)%(Capacity+1)];}
    const Snapshot& at(std::size_t i)const noexcept{return slots[(first+i)%(Capacity+1)];}
    std::array<Snapshot,Capacity+1> slots;
    std::size_t width=0,first=0,count=0,cursor=0;
};
}
