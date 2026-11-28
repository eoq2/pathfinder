// Engine-independent cube simulator. No Geode or game headers here, so it can be
// built and tested on any machine.
#pragma once

#include <cstddef>
#include <vector>

namespace tp {

struct Rect {
    double minX, minY, maxX, maxY;

    // Strict: boxes that only touch do not overlap.
    bool overlaps(Rect const& o) const {
        return minX < o.maxX && maxX > o.minX && minY < o.maxY && maxY > o.minY;
    }
};

enum class Kind { Solid, Hazard };

struct Object {
    Rect box;
    Kind kind;
};

// Cube physics at normal speed, 240 ticks per second (GD 2.2).
// Sources are noted per value. "Measured" means read from the mod's own logs in GD
// 2.2081 (0.1.2 testing). "Docs" means the GD Docs player physics pages
// (boomlings.dev), "wiki" the Geometry Dash wiki. UNVERIFIED values are guesses.
struct Physics {
    double ticksPerSecond = 240.0;
    // Wiki: 10.386 blocks/s = 311.58 units/s. Measured: 311.580 units in 240 ticks.
    double xSpeed = 5.770002 * 0.9 * 60.0;
    // Docs: 0.216 per tick. Measured: y velocity 11.1800 -> 10.7480 in two ticks.
    double gravity = 0.216;
    // How far y moves per unit of y velocity each tick. Measured: y 105 -> 109.885
    // in the same two ticks, and a 63.84 unit jump peak (sim: 63.85).
    double positionStep = 0.225;
    double jumpVelocity = 11.180032;  // docs: 11.18. Measured: 11.1800
    double maxFallSpeed = 15.0;       // docs: -15
    double halfSize = 15.0;           // docs: 30 unit outer box (hazards, landing)
    double innerHalfSize = 4.5;       // docs: 9 unit inner box (crashing into solids)
    double landingSnap = 10.0;        // UNVERIFIED: not in the docs
    double floorY = 90.0;

    double dx() const { return xSpeed / ticksPerSecond; }
};

// Cube state at the start of a tick. x is not stored: it depends only on the tick.
struct State {
    int tick = 0;
    double y = 105.0;
    double vy = 0.0;
    bool onGround = true;
};

// Largest safety margin step() accepts.
inline constexpr double kMaxMargin = 5.0;

class World {
public:
    World(std::vector<Object> objects, double startX, double startY, Physics physics = {});

    State start() const;
    double xAt(int tick) const { return m_startX + tick * m_physics.dx(); }

    // The tick at which the cube is past every object.
    int goalTick() const { return m_goalTick; }
    Physics const& physics() const { return m_physics; }

    // Advances one tick. `jump` means the button is down on this tick.
    // `margin` grows the deadly boxes, so paths found with it have room for error.
    // Returns false if the cube dies.
    bool step(State& state, bool jump, double margin = 0.0) const;

private:
    template <class Fn>
    void forNearby(double x, Fn&& fn) const;

    std::vector<Object> m_objects;
    std::vector<std::vector<std::size_t>> m_buckets;
    Physics m_physics;
    double m_startX;
    double m_startY;
    int m_goalTick = 1;
};

}  // namespace tp
