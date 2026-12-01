// Macro format tests. Build: g++ -std=c++20 tests/test_macro.cpp src/export/Macro.cpp -o test_macro
#include "../src/export/Macro.hpp"
#include <cstdio>

using namespace pf;

int main() {
    int fails = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++fails; };

    // The example from the spec round-trips exactly.
    const std::string example = "240\n122 1 0\n123 0 1\n124 0 0\n";
    Macro m;
    std::string err;
    check(Macro::parse(example, m, &err) && m.tps == 240 && m.frames.size() == 3, "parse the example");
    check(m.toString() == example, "write it back identically");

    // Inputs from the example: 122 P1 press; 123 P1 release + P2 press; 124 P2 release.
    // The 0 for P2 on frame 122 and for P1 on frame 124 are not releases (nothing was held).
    {
        const auto in = m.inputs();
        const bool ok = in.size() == 4 &&
            in[0].frame == 122 && in[0].player == 1 && in[0].press &&
            in[1].frame == 123 && in[1].player == 1 && !in[1].press &&
            in[2].frame == 123 && in[2].player == 2 && in[2].press &&
            in[3].frame == 124 && in[3].player == 2 && !in[3].press;
        check(ok, "0 is a release only after a 1");
    }
    {
        Macro z;
        check(Macro::parse("240\n5 0 0\n", z, &err) && z.inputs().empty(), "a 0 with nothing held is not a release");
    }

    // record() only writes changes.
    Macro r; r.tps = 240;
    r.record(10, true, false);
    r.record(11, true, false);      // no change -> no line
    r.record(20, false, false);
    r.record(20, true, false);      // same frame replaced -> back to "held", so frame 20 disappears
    r.record(30, false, true);
    check(r.toString() == "240\n10 1 0\n30 0 1\n", "record only on changes");

    // stateAt
    check(m.stateAt(121).p1 == false && m.stateAt(122).p1 == true && m.stateAt(123).p2 == true &&
          !m.stateAt(500).p1 && !m.stateAt(500).p2, "stateAt");

    // Bad files are rejected with a reason.
    check(!Macro::parse("240\n5 1 0\n4 0 0\n", m, &err), "frames must go up");
    check(!Macro::parse("240\n5 2 0\n", m, &err), "only 0/1");
    check(Macro::parse("240\r\n\r\n1 1 0\r\n", m, &err) && m.frames.size() == 1, "Windows line endings");

    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails;
}
