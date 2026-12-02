#pragma once
#include <algorithm>
#include <array>

namespace synthcat::gui {
// Width budget for detector mode, source, solo, mute. No GUI dependency.
// Keep the existing 25 px row and use only the width required on wide panels.
struct ThreeBandDetectorRowLayout final {
    static constexpr int preferredWidth=400;
    static constexpr std::array<int,4> widths(int available) noexcept {
        const auto w=std::clamp(available,0,preferredWidth);
        // Bound before multiplication; exact coverage even for narrow/zero widths.
        const int a=w*105/preferredWidth,b=w*240/preferredWidth,c=w*320/preferredWidth;
        return {a,b-a,c-b,w-c};
    }
};
}
