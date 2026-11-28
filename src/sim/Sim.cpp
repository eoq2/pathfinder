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
        for (auto i : m_buckets[b]) fn(m_objects[i]);
    }
}

bool World::step(State& s, bool jump, double margin) const {
    auto const& p = m_physics;

    // Docs: a click sets the jump velocity first, then gravity still applies on the
    // same tick, so the first tick of a jump moves at 11.18 - 0.216.
    if (jump && s.onGround) s.vy = p.jumpVelocity;
    s.vy = std::max(s.vy - p.gravity * p.velocityStep, -p.maxFallSpeed);
    s.y += s.vy * p.positionStep;
    s.tick += 1;
    s.onGround = false;

    double const x = xAt(s.tick);

    // Land on the highest surface within reach, only while not rising.
    if (s.vy <= 0.0) {
        double const bottom = s.y - p.halfSize;
        bool landed = bottom <= p.floorY;
        double surface = p.floorY;
        forNearby(x, [&](Object const& o) {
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

    double const inner = p.innerHalfSize + margin;
    double const outer = p.halfSize + margin;
    Rect const solidBox{x - inner, s.y - inner, x + inner, s.y + inner};
    Rect const hazardBox{x - outer, s.y - outer, x + outer, s.y + outer};

    bool alive = true;
    forNearby(x, [&](Object const& o) {
        Rect const& mine = o.kind == Kind::Solid ? solidBox : hazardBox;
        if (mine.overlaps(o.box)) alive = false;
    });
    return alive;
}

}  // namespace tp
