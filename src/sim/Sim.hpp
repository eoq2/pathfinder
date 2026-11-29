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

enum class Kind {
    Solid,   // land on top, crash into with the inner box
    Hazard,  // touching it with the outer box kills
    Pad,     // touching it with the outer box launches the cube, no click needed
    Orb,     // clicking while the outer box touches it launches the cube
};

// Which launch a pad or orb gives. Black only exists as an orb.
enum class Color { Yellow, Pink, Red, Black };

struct Object {
    Rect box;
    Kind kind;
    Color color = Color::Yellow;  // pads and orbs only
    // Pads and orbs only. In GD 2.2 a pad or orb fires once per attempt unless its
    // Multi Activate option is on.
    bool multiActivate = false;
};

// Rounds a y velocity the way GD does after gravity (PlayerObject::updateJump,
// win 0x38b900): the fractional part is kept to 3 decimals.
double roundVelocity(double v);

// Cube physics at normal speed. Defaults are for 240 ticks per second (GD 2.2);
// use Physics::forTps for other rates.
// Sources are noted per value. "Measured" means read from the mod's own logs in GD
// 2.2081 (0.1.2 testing). "Docs" means the GD Docs player physics pages
// (boomlings.dev), "wiki" the Geometry Dash wiki. UNVERIFIED values are guesses.
struct Physics {
    double ticksPerSecond = 240.0;
    // Wiki: 10.386 blocks/s = 311.58 units/s. Measured: 311.580 units in 240 ticks.
    double xSpeed = 5.770002 * 0.9 * 60.0;
    // Decompiled: gravity per tick is m_gravity (0.958199) * dt * 0.9, where dt is
    // 60 / tps. Measured: y velocity 11.1800 -> 10.7480 in two ticks.
    double gravity = 0.958199 * 0.225;
    // How far y moves per unit of y velocity each tick: dt * 0.9 (decompiled).
    // Measured: y 105 -> 109.885 in the same two ticks.
    double positionStep = 0.225;
    double jumpVelocity = 11.180032;  // docs: 11.18. Measured: 11.1800
    double maxFallSpeed = 15.0;       // docs: -15
    double halfSize = 15.0;           // docs: 30 unit outer box (hazards, landing)
    double innerHalfSize = 4.5;       // docs: 9 unit inner box (crashing into solids)
    double landingSnap = 10.0;        // decompiled: checkCollisions uses 10 for cube
    double floorY = 90.0;

    // Velocities that pads and orbs set. Docs values, NOT yet measured in game.
    double yellowPad = 16.0;
    double pinkPad = 10.4;
    double redPad = 20.0;
    double yellowOrbScale = 1.0;   // orbs are a multiple of the cube's jump velocity
    double pinkOrbScale = 0.72;
    double redOrbScale = 1.38;
    double blackOrb = -15.0;

    // Fewest ticks between two presses. The game needs the button released for a tick
    // before a new press counts (a held button does not hit the next orb), so this is
    // at least 2. The CPS limit can raise it. At most 255.
    int minPressGap = 2;

    double dx() const { return xSpeed / ticksPerSecond; }

    // y velocity after one tick of gravity, capped and rounded like the game.
    double fall(double vy) const;

    // Physics for another tick rate. cps <= 0 means no click limit.
    static Physics forTps(double tps, double cps = 0.0);

    // The y velocity a pad or orb sets when it fires.
    double launchVelocity(Object const& object) const;
};

// Cube state at the start of a tick. x is not stored: it depends only on the tick.
struct State {
    int tick = 0;
    double y = 105.0;
    double vy = 0.0;
    bool onGround = true;
    // The last pad and orb used, as object indices, or -1. A pad or orb fires once,
    // not again on every tick the cube keeps touching it.
    int lastPad = -1;
    int lastOrb = -1;
    // Single-use pads and orbs already fired that the cube can still reach, sorted.
    // Ones it has moved past are dropped, since they can't be touched again.
    std::vector<int> used;
    // Ticks until the next press is allowed (CPS limit).
    int cooldown = 0;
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
    std::vector<Object> const& objects() const { return m_objects; }

    // Whether a click on this tick does anything: the cube is on the ground or touches
    // an orb it has not used.
    bool canAct(State const& state) const;

    // Advances one tick. `jump` means the button is pressed on this tick.
    // `margin` grows the deadly boxes, so paths found with it have room for error.
    // Returns false if the cube dies.
    bool step(State& state, bool jump, double margin = 0.0) const;

private:
    // Calls fn(index, object) for every object near x.
    template <class Fn>
    void forNearby(double x, Fn&& fn) const;

    // The first unused orb the cube touches at the start of this tick, or -1.
    int touchedOrb(State const& state) const;
    // Whether pad or orb `index` can fire for this state.
    bool available(State const& state, int index) const;
    void markUsed(State& state, int index) const;

    std::vector<Object> m_objects;
    std::vector<std::vector<std::size_t>> m_buckets;
    Physics m_physics;
    double m_startX;
    double m_startY;
    int m_goalTick = 1;
};

}  // namespace tp
