#pragma once

#include "Sim.hpp"

#include <cstddef>
#include <vector>

namespace tp {

struct SearchOptions {
    // Tried in order. Larger margins give paths that tolerate small errors.
    std::vector<double> margins{4.0, 2.0, 0.0};
    // Per margin. Bounds memory and the time the game is frozen.
    std::size_t maxStates = 3'000'000;
};

struct Solution {
    bool solved = false;
    bool outOfBudget = false;
    double margin = 0.0;        // margin of the attempt this result came from
    int furthestTick = 0;
    std::size_t states = 0;     // distinct states in that attempt
    std::vector<int> jumps;     // ticks on which the button goes down
    std::vector<State> path;    // path[t] is the state at the start of tick t
};

Solution solve(World const& world, SearchOptions const& options = {});

// Plays a list of jump ticks through the simulator. True if it reaches the goal.
bool replay(World const& world, std::vector<int> const& jumps, double margin = 0.0);

}  // namespace tp
