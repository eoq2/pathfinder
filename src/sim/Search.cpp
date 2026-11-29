#include "Search.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <unordered_set>

namespace tp {

namespace {

// Exact state identity. Nothing is rounded, so merging two states can never
// throw away a path that would have behaved differently.
struct Key {
    std::uint64_t y;
    std::uint64_t vy;
    std::uint64_t tickAndGround;
    std::uint64_t used;  // last pad and orb
    std::uint64_t usedSet;  // hash of the used single-use pads and orbs

    bool operator==(Key const&) const = default;
};

struct KeyHash {
    std::size_t operator()(Key const& k) const {
        std::uint64_t h = k.y * 0x9E3779B97F4A7C15ull;
        h ^= (h >> 29) ^ (k.vy * 0xBF58476D1CE4E5B9ull);
        h ^= (h >> 31) ^ (k.tickAndGround * 0x94D049BB133111EBull);
        h ^= (h >> 29) ^ (k.used * 0x9E3779B97F4A7C15ull);
        h ^= (h >> 31) ^ (k.usedSet * 0xBF58476D1CE4E5B9ull);
        return static_cast<std::size_t>(h ^ (h >> 32));
    }
};

// 64-bit hash of a sorted index list. Two different lists colliding is very unlikely.
std::uint64_t usedHash(std::vector<int> const& used) {
    std::uint64_t h = 0xCBF29CE484222325ull ^ used.size();
    for (int i : used) {
        h ^= static_cast<std::uint32_t>(i);
        h *= 0x100000001B3ull;
        h ^= h >> 29;
    }
    return h;
}

Key keyOf(State const& s) {
    auto const index = [](int i) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(i)); };
    return {
        std::bit_cast<std::uint64_t>(s.y),
        std::bit_cast<std::uint64_t>(s.vy),
        (static_cast<std::uint64_t>(s.tick) << 9) |
            (static_cast<std::uint64_t>(s.cooldown & 0xFF) << 1) | (s.onGround ? 1u : 0u),
        (index(s.lastPad) << 32) | index(s.lastOrb),
        usedHash(s.used),
    };
}

struct Frame {
    State state;
    bool viaJump;   // whether the button was down on the step that led here
    int tried = 0;  // how many choices have been explored from here
};

// Depth-first search. Time only moves forward, so a state seen before either
// already failed or is on the current path and cannot repeat.
Solution attempt(World const& world, double margin, SearchOptions const& options) {
    Solution result;
    result.margin = margin;
    std::size_t const maxStates = options.maxStates;

    std::unordered_set<Key, KeyHash> seen;
    std::vector<Frame> stack{{world.start(), false}};

    using Clock = std::chrono::steady_clock;
    auto lastReport = Clock::now();
    std::vector<State> branch;
    std::size_t loops = 0;

    while (!stack.empty()) {
        if ((++loops & 0x3FF) == 0) {
            if (options.cancel && options.cancel->load(std::memory_order_relaxed)) {
                result.cancelled = true;
                break;
            }
            auto const now = Clock::now();
            if (options.onProgress &&
                now - lastReport >= std::chrono::milliseconds(options.reportEveryMs)) {
                lastReport = now;
                branch.clear();
                for (auto const& f : stack) branch.push_back(f.state);
                options.onProgress(result.furthestTick, seen.size(), branch);
            }
        }
        Frame& frame = stack.back();
        // The button only matters on the ground or while touching an unused orb.
        int const choices = world.canAct(frame.state) ? 2 : 1;
        if (frame.tried >= choices) {
            stack.pop_back();
            continue;
        }
        // Not jumping is tried first.
        bool const jump = frame.tried++ == 1;

        State next = frame.state;
        if (!world.step(next, jump, margin)) continue;
        if (!seen.insert(keyOf(next)).second) continue;

        result.furthestTick = std::max(result.furthestTick, next.tick);
        stack.push_back({next, jump});  // `frame` is invalid after this

        if (next.tick >= world.goalTick()) {
            result.solved = true;
            for (std::size_t i = 0; i < stack.size(); ++i) {
                result.path.push_back(stack[i].state);
                if (i > 0 && stack[i].viaJump) result.jumps.push_back(stack[i - 1].state.tick);
            }
            break;
        }
        if (seen.size() >= maxStates) {
            result.outOfBudget = true;
            break;
        }
    }

    result.states = seen.size();
    return result;
}

bool sameState(State const& a, State const& b) {
    return a.y == b.y && a.vy == b.vy && a.onGround == b.onGround &&
           a.cooldown == b.cooldown &&
           a.lastPad == b.lastPad && a.lastOrb == b.lastOrb && a.used == b.used;
}

// Tries moving jump number `index` to tick `to`, keeping every other jump where it
// is. Succeeds if every click still does something (on the ground or on an orb) and
// the cube either reaches the goal or gets back to exactly the same state as the
// original path. On success
// `changed` holds the new states, starting at tick min(old, to) + 1.
bool tryMove(World const& world, Solution const& solution, std::size_t index, int to,
             std::vector<State>& changed) {
    int const from = solution.jumps[index];
    State s = solution.path[static_cast<std::size_t>(std::min(from, to))];
    std::size_t next = index + 1;
    changed.clear();

    while (s.tick < world.goalTick()) {
        bool jump = s.tick == to;
        if (next < solution.jumps.size() && s.tick == solution.jumps[next]) {
            jump = true;
            ++next;
        }
        if (jump && !world.canAct(s)) return false;
        if (!world.step(s, jump, solution.margin)) return false;
        changed.push_back(s);
        if (s.tick > std::max(from, to) &&
            sameState(s, solution.path[static_cast<std::size_t>(s.tick)])) {
            return true;
        }
    }
    return true;
}

// The search finds the latest jumps that work. This moves each one to the middle of
// the range of ticks that also work, so playback can be early or late and survive.
void centerJumps(World const& world, Solution& solution) {
    constexpr int kPasses = 4;  // moving one jump can widen its neighbours' ranges
    std::vector<State> changed;

    for (int pass = 0; pass < kPasses; ++pass) {
        bool moved = false;
        for (std::size_t i = 0; i < solution.jumps.size(); ++i) {
            int const now = solution.jumps[i];
            int const floor = i == 0 ? 0 : solution.jumps[i - 1] + 1;
            int const ceiling = i + 1 < solution.jumps.size() ? solution.jumps[i + 1]
                                                               : world.goalTick();
            int first = now;
            while (first > floor && tryMove(world, solution, i, first - 1, changed)) --first;
            int last = now;
            while (last + 1 < ceiling && tryMove(world, solution, i, last + 1, changed)) ++last;

            int const middle = first + (last - first) / 2;
            if (middle == now || !tryMove(world, solution, i, middle, changed)) continue;
            for (auto const& state : changed) {
                solution.path[static_cast<std::size_t>(state.tick)] = state;
            }
            solution.jumps[i] = middle;
            moved = true;
        }
        if (!moved) break;
    }
}

}  // namespace

Solution solve(World const& world, SearchOptions const& options) {
    Solution last;
    for (double margin : options.margins) {
        last = attempt(world, std::clamp(margin, 0.0, kMaxMargin), options);
        if (last.solved || last.cancelled) break;
    }
    if (last.solved) centerJumps(world, last);
    return last;
}

bool replay(World const& world, std::vector<int> const& jumps, double margin) {
    State s = world.start();
    std::size_t next = 0;
    while (s.tick < world.goalTick()) {
        bool const jump = next < jumps.size() && jumps[next] == s.tick;
        if (jump) ++next;
        if (!world.step(s, jump, margin)) return false;
    }
    return true;
}

}  // namespace tp
#include "Search.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <unordered_set>

namespace tp {

namespace {

// Exact state identity. Nothing is rounded, so merging two states can never
// throw away a path that would have behaved differently.
struct Key {
    std::uint64_t y;
    std::uint64_t vy;
    std::uint64_t tickAndGround;
    std::uint64_t used;  // last pad and orb

    bool operator==(Key const&) const = default;
};

struct KeyHash {
    std::size_t operator()(Key const& k) const {
        std::uint64_t h = k.y * 0x9E3779B97F4A7C15ull;
        h ^= (h >> 29) ^ (k.vy * 0xBF58476D1CE4E5B9ull);
        h ^= (h >> 31) ^ (k.tickAndGround * 0x94D049BB133111EBull);
        h ^= (h >> 29) ^ (k.used * 0x9E3779B97F4A7C15ull);
        return static_cast<std::size_t>(h ^ (h >> 32));
    }
};

Key keyOf(State const& s) {
    auto const index = [](int i) { return static_cast<std::uint64_t>(static_cast<std::uint32_t>(i)); };
    return {
        std::bit_cast<std::uint64_t>(s.y),
        std::bit_cast<std::uint64_t>(s.vy),
        (static_cast<std::uint64_t>(s.tick) << 9) |
            (static_cast<std::uint64_t>(s.cooldown & 0xFF) << 1) | (s.onGround ? 1u : 0u),
        (index(s.lastPad) << 32) | index(s.lastOrb),
    };
}

struct Frame {
    State state;
    bool viaJump;   // whether the button was down on the step that led here
    int tried = 0;  // how many choices have been explored from here
};

// Depth-first search. Time only moves forward, so a state seen before either
// already failed or is on the current path and cannot repeat.
Solution attempt(World const& world, double margin, SearchOptions const& options) {
    Solution result;
    result.margin = margin;
    std::size_t const maxStates = options.maxStates;

    std::unordered_set<Key, KeyHash> seen;
    std::vector<Frame> stack{{world.start(), false}};

    using Clock = std::chrono::steady_clock;
    auto lastReport = Clock::now();
    std::vector<State> branch;
    std::size_t loops = 0;

    while (!stack.empty()) {
        if ((++loops & 0x3FF) == 0) {
            if (options.cancel && options.cancel->load(std::memory_order_relaxed)) {
                result.cancelled = true;
                break;
            }
            auto const now = Clock::now();
            if (options.onProgress &&
                now - lastReport >= std::chrono::milliseconds(options.reportEveryMs)) {
                lastReport = now;
                branch.clear();
                for (auto const& f : stack) branch.push_back(f.state);
                options.onProgress(result.furthestTick, seen.size(), branch);
            }
        }
        Frame& frame = stack.back();
        // The button only matters on the ground or while touching an unused orb.
        int const choices = world.canAct(frame.state) ? 2 : 1;
        if (frame.tried >= choices) {
            stack.pop_back();
            continue;
        }
        // Not jumping is tried first.
        bool const jump = frame.tried++ == 1;

        State next = frame.state;
        if (!world.step(next, jump, margin)) continue;
        if (!seen.insert(keyOf(next)).second) continue;

        result.furthestTick = std::max(result.furthestTick, next.tick);
        stack.push_back({next, jump});  // `frame` is invalid after this

        if (next.tick >= world.goalTick()) {
            result.solved = true;
            for (std::size_t i = 0; i < stack.size(); ++i) {
                result.path.push_back(stack[i].state);
                if (i > 0 && stack[i].viaJump) result.jumps.push_back(stack[i - 1].state.tick);
            }
            break;
        }
        if (seen.size() >= maxStates) {
            result.outOfBudget = true;
            break;
        }
    }

    result.states = seen.size();
    return result;
}

bool sameState(State const& a, State const& b) {
    return a.y == b.y && a.vy == b.vy && a.onGround == b.onGround &&
           a.cooldown == b.cooldown &&
           a.lastPad == b.lastPad && a.lastOrb == b.lastOrb;
}

// Tries moving jump number `index` to tick `to`, keeping every other jump where it
// is. Succeeds if every click still does something (on the ground or on an orb) and
// the cube either reaches the goal or gets back to exactly the same state as the
// original path. On success
// `changed` holds the new states, starting at tick min(old, to) + 1.
bool tryMove(World const& world, Solution const& solution, std::size_t index, int to,
             std::vector<State>& changed) {
    int const from = solution.jumps[index];
    State s = solution.path[static_cast<std::size_t>(std::min(from, to))];
    std::size_t next = index + 1;
    changed.clear();

    while (s.tick < world.goalTick()) {
        bool jump = s.tick == to;
        if (next < solution.jumps.size() && s.tick == solution.jumps[next]) {
            jump = true;
            ++next;
        }
        if (jump && !world.canAct(s)) return false;
        if (!world.step(s, jump, solution.margin)) return false;
        changed.push_back(s);
        if (s.tick > std::max(from, to) &&
            sameState(s, solution.path[static_cast<std::size_t>(s.tick)])) {
            return true;
        }
    }
    return true;
}

// The search finds the latest jumps that work. This moves each one to the middle of
// the range of ticks that also work, so playback can be early or late and survive.
void centerJumps(World const& world, Solution& solution) {
    constexpr int kPasses = 4;  // moving one jump can widen its neighbours' ranges
    std::vector<State> changed;

    for (int pass = 0; pass < kPasses; ++pass) {
        bool moved = false;
        for (std::size_t i = 0; i < solution.jumps.size(); ++i) {
            int const now = solution.jumps[i];
            int const floor = i == 0 ? 0 : solution.jumps[i - 1] + 1;
            int const ceiling = i + 1 < solution.jumps.size() ? solution.jumps[i + 1]
                                                               : world.goalTick();
            int first = now;
            while (first > floor && tryMove(world, solution, i, first - 1, changed)) --first;
            int last = now;
            while (last + 1 < ceiling && tryMove(world, solution, i, last + 1, changed)) ++last;

            int const middle = first + (last - first) / 2;
            if (middle == now || !tryMove(world, solution, i, middle, changed)) continue;
            for (auto const& state : changed) {
                solution.path[static_cast<std::size_t>(state.tick)] = state;
            }
            solution.jumps[i] = middle;
            moved = true;
        }
        if (!moved) break;
    }
}

}  // namespace

Solution solve(World const& world, SearchOptions const& options) {
    Solution last;
    for (double margin : options.margins) {
        last = attempt(world, std::clamp(margin, 0.0, kMaxMargin), options);
        if (last.solved || last.cancelled) break;
    }
    if (last.solved) centerJumps(world, last);
    return last;
}

bool replay(World const& world, std::vector<int> const& jumps, double margin) {
    State s = world.start();
    std::size_t next = 0;
    while (s.tick < world.goalTick()) {
        bool const jump = next < jumps.size() && jumps[next] == s.tick;
        if (jump) ++next;
        if (!world.step(s, jump, margin)) return false;
    }
    return true;
}

}  // namespace tp
