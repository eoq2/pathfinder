#include "Search.hpp"

#include <algorithm>
#include <bit>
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

    bool operator==(Key const&) const = default;
};

struct KeyHash {
    std::size_t operator()(Key const& k) const {
        std::uint64_t h = k.y * 0x9E3779B97F4A7C15ull;
        h ^= (h >> 29) ^ (k.vy * 0xBF58476D1CE4E5B9ull);
        h ^= (h >> 31) ^ (k.tickAndGround * 0x94D049BB133111EBull);
        return static_cast<std::size_t>(h ^ (h >> 32));
    }
};

Key keyOf(State const& s) {
    return {
        std::bit_cast<std::uint64_t>(s.y),
        std::bit_cast<std::uint64_t>(s.vy),
        (static_cast<std::uint64_t>(s.tick) << 1) | (s.onGround ? 1u : 0u),
    };
}

struct Frame {
    State state;
    bool viaJump;   // whether the button was down on the step that led here
    int tried = 0;  // how many choices have been explored from here
};

// Depth-first search. Time only moves forward, so a state seen before either
// already failed or is on the current path and cannot repeat.
Solution attempt(World const& world, double margin, std::size_t maxStates) {
    Solution result;
    result.margin = margin;

    std::unordered_set<Key, KeyHash> seen;
    std::vector<Frame> stack{{world.start(), false}};

    while (!stack.empty()) {
        Frame& frame = stack.back();
        // The button only matters while the cube is on the ground.
        int const choices = frame.state.onGround ? 2 : 1;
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

}  // namespace

Solution solve(World const& world, SearchOptions const& options) {
    Solution last;
    for (double margin : options.margins) {
        last = attempt(world, std::clamp(margin, 0.0, kMaxMargin), options.maxStates);
        if (last.solved) break;
    }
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
