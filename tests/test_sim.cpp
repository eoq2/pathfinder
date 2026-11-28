// Standalone tests for the simulator and search. They check that the code does what
// it is designed to do. They do NOT check that it matches the real game.
#include "../src/sim/Search.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace tp;

static int failures = 0;
#define CHECK(cond)                                                    \
    do {                                                               \
        if (!(cond)) {                                                 \
            std::printf("FAIL line %d: %s\n", __LINE__, #cond);        \
            ++failures;                                                \
        }                                                              \
    } while (0)

// Boxes shaped like a 30 unit block and a floor spike's hitbox.
static Object block(double cx, double cy) {
    return {{cx - 15, cy - 15, cx + 15, cy + 15}, Kind::Solid};
}
static Object spike(double cx, double cy = 105) {
    return {{cx - 3, cy - 6, cx + 3, cy + 6}, Kind::Hazard};
}
static World make(std::vector<Object> objects) { return World(std::move(objects), 0.0, 105.0); }

// Every choice, no merging of states. Slow but obviously complete.
static bool exhaustive(World const& w, State s) {
    if (s.tick >= w.goalTick()) return true;
    for (int c = 0; c < (s.onGround ? 2 : 1); ++c) {
        State n = s;
        if (w.step(n, c == 1) && exhaustive(w, n)) return true;
    }
    return false;
}

static void checkSolved(World const& w, Solution const& s) {
    CHECK(s.solved);
    if (!s.solved) return;
    CHECK(replay(w, s.jumps, s.margin));
    CHECK(replay(w, s.jumps, 0.0));
    CHECK(static_cast<int>(s.path.size()) == w.goalTick() + 1);
    for (std::size_t t = 0; t < s.path.size(); ++t) CHECK(s.path[t].tick == static_cast<int>(t));
}

int main() {
    {  // empty level
        auto w = make({});
        auto s = solve(w);
        checkSolved(w, s);
        CHECK(s.jumps.empty());
    }
    {  // first tick of a jump: velocity is set, then gravity applies (docs)
        auto w = make({});
        auto const& p = w.physics();
        State s = w.start();
        CHECK(w.step(s, true));
        CHECK(std::abs(s.vy - (p.jumpVelocity - p.gravity * p.velocityStep)) < 1e-12);
        CHECK(std::abs(s.vy - 10.964) < 0.001);  // docs: 11.18 - 0.216
        CHECK(std::abs(s.y - (105 + s.vy * p.positionStep)) < 1e-12);
        CHECK(!s.onGround);
    }
    // Shape of one jump, for both vertical steps. Air time does not depend on the
    // vertical step; height does.
    CHECK(Physics{}.positionStep == 0.25);
    for (double positionStep : {Physics{}.positionStep, kLegacyPositionStep}) {
        Physics physics;
        physics.positionStep = positionStep;
        World w({}, 0.0, 105.0, physics);
        State s = w.start();
        CHECK(w.step(s, true));
        double peak = s.y;
        int ticks = 1;
        while (!s.onGround && ticks < 1000) {
            w.step(s, false);
            peak = std::max(peak, s.y);
            ++ticks;
        }
        double const height = peak - 105;
        std::printf("jump (step %.3f): %d ticks, height %.2f units, %.1f units forward\n",
                    positionStep, ticks, height, ticks * w.physics().dx());
        CHECK(ticks == 103);
        if (positionStep == kLegacyPositionStep) CHECK(height > 63.5 && height < 64.5);
        else CHECK(height > 70.5 && height < 71.5);
        CHECK(std::abs(s.y - 105) < 1e-9);
    }
    {  // one spike needs a jump
        auto w = make({spike(300)});
        CHECK(!replay(w, {}));
        auto s = solve(w);
        checkSolved(w, s);
        CHECK(s.jumps.size() == 1);
        CHECK(s.margin == 4.0);
    }
    {  // three spikes in a row
        auto w = make({spike(300), spike(330), spike(360)});
        checkSolved(w, solve(w));
    }
    {  // too many spikes to clear
        std::vector<Object> o;
        for (int i = 0; i < 10; ++i) o.push_back(spike(300 + i * 30));
        auto w = make(o);
        auto s = solve(w);
        CHECK(!s.solved);
        CHECK(!s.outOfBudget);
        CHECK(s.furthestTick > 0 && s.furthestTick < w.goalTick());
    }
    {  // a block in the way
        auto w = make({block(315, 105)});
        CHECK(!replay(w, {}));
        checkSolved(w, solve(w));
    }
    {  // stairs, then walking off a ledge back to the floor
        std::vector<Object> o{block(315, 105), block(405, 105), block(405, 135),
                              block(435, 105), block(435, 135),
                              spike(900)};  // far spike so there is room to land
        auto w = make(o);
        auto s = solve(w);
        checkSolved(w, s);
        if (s.solved) {
            bool onTop = false, backDown = false;
            for (auto const& st : s.path) {
                if (st.onGround && st.y > 164) onTop = true;
                else if (onTop && st.onGround && std::abs(st.y - 105) < 1e-9) backDown = true;
            }
            std::printf("stairs: stood on top %d, got back to the floor %d\n", onTop, backDown);
            CHECK(std::any_of(s.path.begin(), s.path.end(),
                              [](State const& st) { return st.y > 160; }));
            CHECK(std::abs(s.path[static_cast<std::size_t>((700) / w.physics().dx())].y - 105) < 1e-9);
        }
    }
    {  // standing on a long platform stays stable
        std::vector<Object> o;
        for (int i = 0; i < 20; ++i) o.push_back(block(315 + i * 30, 105));
        for (int i = 1; i < 19; ++i) o.push_back(spike(315 + i * 30, 96));  // buried, harmless on top
        auto w = make(o);
        checkSolved(w, solve(w));
    }
    {  // budget is respected
        auto w = make({spike(3000)});
        auto s = solve(w, {{0.0}, 50});
        CHECK(!s.solved);
        CHECK(s.outOfBudget);
    }
    {  // random small layouts: the search must agree with trying everything
        std::mt19937 rng(12345);
        int solvable = 0, impossible = 0;
        for (int n = 0; n < 400; ++n) {
            std::vector<Object> o;
            int const count = 2 + static_cast<int>(rng() % 9);
            for (int i = 0; i < count; ++i) {
                double const cx = 120 + static_cast<double>(rng() % 270);
                if (rng() % 2) o.push_back(spike(cx, 105 + 30.0 * (rng() % 3)));
                else o.push_back(block(cx, 105 + 30.0 * (rng() % 3)));
            }
            auto w = make(o);
            bool const truth = exhaustive(w, w.start());
            auto s = solve(w, {{0.0}, 5'000'000});
            CHECK(s.solved == truth);
            if (s.solved) CHECK(replay(w, s.jumps));
            truth ? ++solvable : ++impossible;
        }
        std::printf("random layouts: %d solvable, %d impossible\n", solvable, impossible);
        CHECK(solvable > 20 && impossible > 20);
    }
    {  // timing on a long level
        std::vector<Object> o;
        for (int i = 1; i <= 120; ++i) o.push_back(spike(i * 210.0));
        auto w = make(o);
        auto s = solve(w);
        checkSolved(w, s);
        std::printf("long level: %d ticks, %zu jumps, %zu states\n",
                    w.goalTick(), s.jumps.size(), s.states);
    }

    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
