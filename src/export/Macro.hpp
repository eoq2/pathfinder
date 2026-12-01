// Macro.hpp - the export format.
//
//   240          <- TPS
//   122 1 0      <- frame, player 1 held (1) or released (0), player 2 held or released
//   123 0 1
//   124 0 0
//
// One line per frame where either player's state changes. A 1 is a press only if that player
// wasn't already held; a 0 is a release only if there was a 1 before it (otherwise it just
// means "still not held"). "frame" is the number of physics
// steps already done when the input happens, so "122 1 0" means: after step 122, player 1
// presses (it acts in step 123). Both players start released.
#pragma once
#include <string>
#include <vector>

namespace pf {

struct MacroFrame {
    int frame = 0;
    bool p1 = false;
    bool p2 = false;
};

// A press or release, derived from the state changes.
struct MacroInput {
    int frame = 0;
    int player = 1;      // 1 or 2
    bool press = true;   // false = release
};

struct Macro {
    int tps = 240;
    std::vector<MacroFrame> frames;

    // Record the players' state at a frame. Adds a line only when the state changes; a second
    // call for the same frame replaces that frame's line.
    void record(int frame, bool p1, bool p2);

    // State of both players during the step after `frame` (what the search and playback use).
    MacroFrame stateAt(int frame) const;

    // The presses and releases the lines stand for, in order (player 1 before player 2 on a frame).
    std::vector<MacroInput> inputs() const;

    std::string toString() const;
    static bool parse(const std::string& text, Macro& out, std::string* error = nullptr);
    bool save(const std::string& path) const;
    static bool load(const std::string& path, Macro& out, std::string* error = nullptr);
};

} // namespace pf
