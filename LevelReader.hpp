// Turns the loaded level into simulator objects.
#pragma once

#include "../sim/Sim.hpp"

#include <Geode/Geode.hpp>

#include <string>
#include <vector>

namespace tp {

struct LevelData {
    std::vector<Object> objects;
    // Anything the simulator cannot handle. If not empty, do not search.
    std::vector<std::string> problems;
};

LevelData readLevel(PlayLayer* layer);

}  // namespace tp
