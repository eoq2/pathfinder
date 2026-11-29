#include "Sim.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace tp {

namespace {

constexpr double kBucketWidth = 90.0;

std::size_t bucketOf(double x) {
    return x <= 0.0 ? 0 : static_cast<std::size_t>(x / kBucketWidth);
}

}  // namespace

double roundVelocity(double v) {
    double const whole = static_cast<double>(static_cast<long long>(v));
    if (v == whole) return v;
    return std::round((v - whole) * 1000.0) / 1000.0 + whole;
}

double Physics::fall(double vy) const {
    return roundVelocity(std::max(vy - gravity, -maxFallSpeed));
}

Physics Physics::forTps(double tps, double cps) {
    Physics p;
    tps = std::clamp(tps, 30.0, 100000.0);
    double const step = 60.0 / tps * 0.9;
    p.ticksPerSecond = tps;
    p.positionStep = step;
    p.gravity = 0.958199 * step;
    if (cps > 0.0) {
        p.minPressGap = std::clamp(static_cast<int>(std::ceil(tps / cps)), 2, 255);
    }
    return p;
}

double Physics::launchVelocity(Object const& object) const {
    if (object.kind == Kind::Pad) {
        switch (object.color) {
            case Color::Pink: return pinkPad;
            case Color::Red: return redPad;
            default: return yellowPad;
        }
    }
    switch (object.color) {
        case Color::Pink: return jumpVelocity * pinkOrbScale;
        case Color::Red: return jumpVelocity * redOrbScale;
        case Color::Black: return blackOrb;
        default: return jumpVelocity * yellowOrbScale;
    }
}

World::World(std::vector<Object> objects, double startX, double startY, Physics physics)
    : m_objects(std::move(objects)), m_physics(physics), m_startX(startX), m_startY(startY) {
    double lastX = startX;
    for (std::size_t i = 0; i < m_objects.size(); ++i) {
        auto const& box = m_objects[i].box;
        lastX = std::max(lastX, box.maxX);
        auto const first = bucketOf(box.minX);
        auto const last = bucketOf(box.maxX);
        if (m_buckets.size() <= last) m_buckets.resize(last + 1);
        for (auto b = first; b <= last; ++b) m_buckets[b].push_back(i);
    }
    double const endX = lastX + m_physics.halfSize + 30.0;
    m_goalTick = std::max(1, static_cast<int>(std::ceil((endX - startX) / m_physics.dx())));
}

State World::start() const {
    State s;
    s.y = m_startY;
    return s;
}

template <class Fn>
void World::forNearby(double x, Fn&& fn) const {
    if (m_buckets.empty()) return;
    double const reach = m_physics.halfSize + kMaxMargin;
    auto const first = bucketOf(x - reach);
    auto const last = std::min(bucketOf(x + reach), m_buckets.size() - 1);
    // An object spanning two buckets is visited twice; every check is repeatable.
    for (auto b = first; b <= last; ++b) {
        for (auto i : m_buckets[b]) fn(static_cast<int>(i), m_objects[i]);
    }
}

bool World::available(State const& s, int index) const {
    auto const& o = m_objects[static_cast<std::size_t>(index)];
    if (o.multiActivate) return index != (o.kind == Kind::Pad ? s.lastPad : s.lastOrb);
    return !std::binary_search(s.used.begin(), s.used.end(), index);
}

void World::markUsed(State& s, int index) const {
    auto const& o = m_objects[static_cast<std::size_t>(index)];
    (o.kind == Kind::Pad ? s.lastPad : s.lastOrb) = index;
    if (!o.multiActivate) s.used.insert(std::lower_bound(s.used.begin(), s.used.end(), index), index);
}

int World::touchedOrb(State const& s) const {
    double const x = xAt(s.tick);
    double const h = m_physics.halfSize;
    Rect const outer{x - h, s.y - h, x + h, s.y + h};
    int found = -1;
    forNearby(x, [&](int i, Object const& o) {
        if (found < 0 && o.kind == Kind::Orb && available(s, i) && outer.overlaps(o.box)) {
            found = i;
        }
    });
    return found;
}

bool World::canAct(State const& s) const {
    if (s.cooldown > 0) return false;
    return s.onGround || touchedOrb(s) >= 0;
}

bool World::step(State& s, bool jump, double margin) const {
    auto const& p = m_physics;

    // Docs and measured: a click sets the jump velocity first, then gravity still
    // applies on the same tick, so the first tick of a jump moves at 11.18 - 0.216.
    // UNVERIFIED: orbs are assumed to work the same way, and to win over a jump from
    // the ground when the cube touches one there.
    if (jump) {
        int const orb = touchedOrb(s);
        if (orb >= 0) {
            s.vy = p.launchVelocity(m_objects[static_cast<std::size_t>(orb)]);
            markUsed(s, orb);
        } else if (s.onGround) {
            s.vy = p.jumpVelocity;
        }
    }
    if (jump) {
        s.cooldown = p.minPressGap - 1;
    } else if (s.cooldown > 0) {
        --s.cooldown;
    }
    s.vy = p.fall(s.vy);
    s.y += s.vy * p.positionStep;
    s.tick += 1;
    s.onGround = false;

    double const x = xAt(s.tick);

    // Forget used pads and orbs the cube has moved past.
    if (!s.used.empty()) {
        double const behind = x - p.halfSize - kMaxMargin;
        std::erase_if(s.used, [&](int i) {
            return m_objects[static_cast<std::size_t>(i)].box.maxX < behind;
        });
    }

    // Land on the highest surface within reach, only while not rising.
    if (s.vy <= 0.0) {
        double const bottom = s.y - p.halfSize;
        bool landed = bottom <= p.floorY;
        double surface = p.floorY;
        forNearby(x, [&](int, Object const& o) {
            if (o.kind != Kind::Solid) return;
            if (o.box.maxX <= x - p.halfSize || o.box.minX >= x + p.halfSize) return;
            double const depth = o.box.maxY - bottom;
            if (depth < 0.0 || depth > p.landingSnap) return;
            if (!landed || o.box.maxY > surface) surface = o.box.maxY;
            landed = true;
        });
        if (landed) {
            s.y = surface + p.halfSize;
            s.vy = 0.0;
            s.onGround = true;
        }
    }

    // Pads fire on touch after the move, so their velocity is first used next tick,
    // where gravity applies before the cube moves, like a jump. UNVERIFIED in game.
    {
        double const h = p.halfSize;
        Rect const outer{x - h, s.y - h, x + h, s.y + h};
        int pad = -1;
        forNearby(x, [&](int i, Object const& o) {
            if (pad < 0 && o.kind == Kind::Pad && available(s, i) && outer.overlaps(o.box)) {
                pad = i;
            }
        });
        if (pad >= 0) {
            s.vy = p.launchVelocity(m_objects[static_cast<std::size_t>(pad)]);
            s.onGround = false;
            markUsed(s, pad);
        }
    }

    double const inner = p.innerHalfSize + margin;
    double const outer = p.halfSize + margin;
    Rect const solidBox{x - inner, s.y - inner, x + inner, s.y + inner};
    Rect const hazardBox{x - outer, s.y - outer, x + outer, s.y + outer};

    bool alive = true;
    forNearby(x, [&](int, Object const& o) {
        if (o.kind == Kind::Solid) {
            if (solidBox.overlaps(o.box)) alive = false;
        } else if (o.kind == Kind::Hazard) {
            if (hazardBox.overlaps(o.box)) alive = false;
        }
    });
    return alive;
}

}  // namespace tp
