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

// STARTING ESTIMATES. These are community-reported figures written from memory and
// have NOT been verified against the game. Tune them using the mod's
// "diverged at tick" log lines.
struct Physics {
    double ticksPerSecond = 240.0;
    double xSpeed = 5.770002 * 0.9 * 60.0;  // units per second at normal speed
    double velocityStep = 0.225;            // time unit used by y velocity, per tick
    double gravity = 0.958199;
    double jumpVelocity = 11.180032;
    double maxFallSpeed = 15.0;
    double halfSize = 15.0;       // outer box, used for hazards and landing
    double innerHalfSize = 4.5;   // inner box, touching a solid with it kills
    double landingSnap = 10.0;    // how far below a top edge the cube still lands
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
