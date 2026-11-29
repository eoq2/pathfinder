#include <atomic>
// Standalone tests for the simulator and search. They check that the code does what
// it is designed to do. They do NOT check that it matches the real game.
#include "../src/sim/Macro.hpp"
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
// A pad lying on the floor and an orb hanging in the air. GD's real hitboxes come from
// the game when the mod reads a level; these sizes are only for the tests.
static Object pad(double cx, Color color = Color::Yellow) {
    return {{cx - 12, 90, cx + 12, 94}, Kind::Pad, color};
}
static Object orb(double cx, double cy, Color color = Color::Yellow) {
    return {{cx - 18, cy - 18, cx + 18, cy + 18}, Kind::Orb, color};
}
static SearchOptions opts(std::vector<double> margins, std::size_t maxStates) {
    SearchOptions o;
    o.margins = std::move(margins);
    o.maxStates = maxStates;
    return o;
}

static World make(std::vector<Object> objects) { return World(std::move(objects), 0.0, 105.0); }

// Every choice, no merging of states. Slow but obviously complete.
static bool exhaustive(World const& w, State s) {
    if (s.tick >= w.goalTick()) return true;
    for (int c = 0; c < (w.canAct(s) ? 2 : 1); ++c) {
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
    {  // start of a jump: velocity is set, then gravity applies on the same tick
        auto w = make({});
        auto const& p = w.physics();
        State s = w.start();
        CHECK(w.step(s, true));
        CHECK(std::abs(s.vy - p.fall(p.jumpVelocity)) < 1e-12);
        CHECK(std::abs(s.y - (105 + s.vy * p.positionStep)) < 1e-12);
        CHECK(!s.onGround);
        CHECK(w.step(s, false));
        // Measured in game two ticks into a jump: y=109.885 yvel=10.7480.
        CHECK(std::abs(s.y - 109.885) < 0.001);
        CHECK(std::abs(s.vy - 10.7480) < 0.0001);
    }
    {  // shape of one jump
        auto w = make({});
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
        std::printf("jump: %d ticks, height %.2f units, %.1f units forward\n",
                    ticks, height, ticks * w.physics().dx());
        CHECK(ticks == 103);
        CHECK(std::abs(height - 63.84) < 0.02);  // measured in game: 63.84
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
        auto s = solve(w, opts({0.0}, 50));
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
            auto s = solve(w, opts({0.0}, 5'000'000));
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

    {  // a pad fires on touch, without a click, and only once
        for (Color color : {Color::Yellow, Color::Pink, Color::Red}) {
            auto w = make({pad(240, color)});
            double const launch = w.physics().launchVelocity(pad(240, color));
            State s = w.start();
            int ticks = 0;
            while (s.vy < 1.0 && ticks++ < 1000) CHECK(w.step(s, false));
            CHECK(s.vy == launch);
            CHECK(s.lastPad == 0);
            CHECK(!s.onGround);
            CHECK(w.step(s, false));
            CHECK(std::abs(s.vy - w.physics().fall(launch)) < 1e-12);  // not re-fired
        }
        Physics const p;
        CHECK(p.launchVelocity(pad(0, Color::Yellow)) == 16.0);
        CHECK(p.launchVelocity(pad(0, Color::Pink)) == 10.4);
        CHECK(p.launchVelocity(pad(0, Color::Red)) == 20.0);
    }
    {  // an orb fires on a click while touching it, once
        auto w = make({orb(300, 150)});
        auto const& p = w.physics();
        State s;
        s.tick = static_cast<int>(std::lround(300 / p.dx()));
        s.y = 150;
        s.vy = -1.0;
        s.onGround = false;
        CHECK(w.canAct(s));
        CHECK(w.step(s, true));
        CHECK(std::abs(s.vy - p.fall(p.jumpVelocity)) < 1e-12);
        CHECK(s.lastOrb == 0);
        CHECK(!w.canAct(s));  // still touching it, but already used
        double const before = s.vy;
        CHECK(w.step(s, true));  // a second click does nothing
        CHECK(std::abs(s.vy - p.fall(before)) < 1e-12);

        State air;  // a click in the air away from any orb does nothing
        air.tick = 10;
        air.y = 200;
        air.vy = 2.0;
        air.onGround = false;
        CHECK(!w.canAct(air));
        CHECK(w.step(air, true));
        CHECK(std::abs(air.vy - p.fall(2.0)) < 1e-12);
    }
    {  // orb launch velocities (docs): yellow = jump, pink x0.72, red x1.38, black -15
        Physics const p;
        CHECK(p.launchVelocity(orb(0, 0, Color::Yellow)) == p.jumpVelocity);
        CHECK(std::abs(p.launchVelocity(orb(0, 0, Color::Pink)) - 8.0496) < 0.001);
        CHECK(std::abs(p.launchVelocity(orb(0, 0, Color::Red)) - 15.4284) < 0.001);
        CHECK(p.launchVelocity(orb(0, 0, Color::Black)) == -15.0);

        auto w = make({orb(300, 150, Color::Black)});
        State s;
        s.tick = static_cast<int>(std::lround(300 / p.dx()));
        s.y = 150;
        s.vy = 3.0;
        s.onGround = false;
        CHECK(w.step(s, true));
        CHECK(s.vy == -15.0);  // -15, then gravity, capped at the fall speed limit
    }
    {  // a pad clears a spike row that a jump cannot
        std::vector<Object> spikes;
        for (int i = 0; i < 4; ++i) spikes.push_back(spike(300 + i * 30));
        auto plain = make(spikes);
        CHECK(!solve(plain).solved);
        spikes.push_back(pad(240));
        auto w = make(spikes);
        checkSolved(w, solve(w));
    }
    {  // an orb click mid-air clears a spike row that a jump cannot
        std::vector<Object> spikes;
        for (int i = 0; i < 6; ++i) spikes.push_back(spike(300 + i * 30));
        auto plain = make(spikes);
        CHECK(!solve(plain).solved);
        spikes.push_back(orb(360, 150));
        auto w = make(spikes);
        auto s = solve(w);
        checkSolved(w, s);
        if (s.solved) {
            bool midAir = false;
            for (int j : s.jumps) {
                if (!s.path[static_cast<std::size_t>(j)].onGround) midAir = true;
            }
            CHECK(midAir);
            CHECK(!replay(w, {s.jumps.front()}));  // the jump alone is not enough
        }
    }

    {  // macro format
        CHECK(makeMacro({142}, 240) == "240\n142 1 0\n143 0 0\n");  // the example format
        CHECK(makeMacro({}, 240) == "240\n");
        CHECK(makeMacro({10, 120}, 240, 2, -1) == "240\n9 1 0\n11 0 0\n119 1 0\n121 0 0\n");
        // Frames never go below 0, and each press is released before the next one.
        CHECK(makeMacro({0, 2}, 240, 5, -3) == "240\n0 1 0\n1 0 0\n2 1 0\n7 0 0\n");
    }
    {  // a solved level's macro presses on exactly the jump ticks
        auto w = make({spike(300), spike(900)});
        auto s = solve(w);
        checkSolved(w, s);
        std::string expected = "240\n";
        for (int j : s.jumps) {
            expected += std::to_string(j) + " 1 0\n" + std::to_string(j + 1) + " 0 0\n";
        }
        CHECK(makeMacro(s.jumps, 240) == expected);
    }

    {  // other tick rates: same jump height within a unit
        auto const p = Physics::forTps(360.0);
        World w({spike(300), spike(900)}, 0.0, 105.0, p);
        auto s = solve(w);
        CHECK(s.solved);
        CHECK(replay(w, s.jumps));
    }
    {  // CPS limit: presses are at least minPressGap ticks apart
        auto const p = Physics::forTps(240.0, 4.0);
        CHECK(p.minPressGap == 60);
        World w({spike(300), spike(420), spike(900)}, 0.0, 105.0, p);
        auto s = solve(w);
        for (std::size_t i = 1; i < s.jumps.size(); ++i) {
            CHECK(s.jumps[i] - s.jumps[i - 1] >= p.minPressGap);
        }
        if (s.solved) CHECK(replay(w, s.jumps));
    }
    {  // cancel stops the search, progress is reported
        std::atomic<bool> cancel{true};
        SearchOptions o;
        o.cancel = &cancel;
        auto w = make({spike(300)});
        auto s = solve(w, o);
        CHECK(!s.solved || s.cancelled == false);
        int calls = 0;
        SearchOptions o2;
        o2.reportEveryMs = 0;
        o2.onProgress = [&](int, std::size_t, std::vector<State> const&) { ++calls; };
        std::vector<Object> many;
        for (int i = 0; i < 200; ++i) many.push_back(spike(300 + i * 240.0));
        auto s2 = solve(make(many), o2);
        CHECK(s2.solved);
        CHECK(calls > 0);
    }

    {  // a row of pads under black orbs under spikes: each pad and orb fires once
        for (Color padColor : {Color::Pink, Color::Yellow, Color::Red}) {
            std::vector<Object> row;
            for (int k = 0; k < 6; ++k) {
                double const cx = 300 + 30 * k;
                row.push_back(spike(cx, 141));
                row.push_back(orb(cx, 105, Color::Black));
                row.push_back(pad(cx, padColor));
            }
            auto w = make(row);
            auto s = solve(w);
            std::printf("pad/black orb row (pad %d): solved=%d jumps=%zu\n",
                        static_cast<int>(padColor), s.solved, s.jumps.size());
            CHECK(s.solved);
            for (std::size_t i = 1; i < s.jumps.size(); ++i) CHECK(s.jumps[i] - s.jumps[i - 1] >= 2);
        }
    }

    std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
