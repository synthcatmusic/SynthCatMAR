#pragma once
#include <cstdint>
#include <limits>
#include <optional>

namespace synthcat::eq {
// Single audio owner. Observe once per host callback, before the chain splits it.
// A discontinuity is sticky for the current calibration generation. Missing
// host timestamps are tolerated; no claim of detecting unreported seeks.
class EQAutoGainTransport {
public:
    void observe(std::uint64_t token,std::uint32_t count,bool eligible,
                 std::optional<std::int64_t> position={}) noexcept {
        if(token!=adopted){adopted=token;fault=false;next.reset();}
        if(!(token&1u)||fault||!count)return;
        if(!eligible||(position&&next&&*position!=*next)||
           (position&&*position>std::numeric_limits<std::int64_t>::max()-count)){
            fault=true;next.reset();return;
        }
        next=position?std::optional<std::int64_t>(*position+count):std::nullopt;
    }
    std::uint64_t token()const noexcept{return adopted;}
    bool valid()const noexcept{return (adopted&1u)&&!fault;}
private:
    std::uint64_t adopted=0;bool fault=false;
    std::optional<std::int64_t> next;
};
}
