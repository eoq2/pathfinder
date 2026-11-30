#include "Macro.hpp"

#include <algorithm>
#include <cstddef>

namespace tp {

std::string makeMacro(std::vector<int> const& jumps, int ticksPerSecond, int holdTicks,
                      int frameOffset) {
    std::string out = std::to_string(ticksPerSecond) + "\n";
    int lastRelease = -1;  // frames never go below 0

    for (std::size_t i = 0; i < jumps.size(); ++i) {
        int const press = std::max(jumps[i] + frameOffset, lastRelease + 1);
        int release = press + std::max(holdTicks, 1);
        if (i + 1 < jumps.size()) release = std::min(release, jumps[i + 1] + frameOffset - 1);
        release = std::max(release, press + 1);

        out += std::to_string(press) + " 1 0\n";
        out += std::to_string(release) + " 0 0\n";
        lastRelease = release;
    }
    return out;
}

}  // namespace tp
