// Turns a list of jump ticks into a plain text macro for another bot to play.
#pragma once

#include <string>
#include <vector>

namespace tp {

// Format: the first line is the tick rate. Every other line is "<frame> <p1> <p2>",
// written whenever a button changes: 1 means the button goes down, 0 means it comes up.
// Player 2 is always 0. For example, one jump on tick 142 held for one tick:
//
//     240
//     142 1 0
//     143 0 0
//
// `frameOffset` is added to every frame. Each press is held for `holdTicks` ticks
// (at least 1), but always released before the next press.
std::string makeMacro(std::vector<int> const& jumps, int ticksPerSecond, int holdTicks = 1,
                      int frameOffset = 0);

}  // namespace tp
