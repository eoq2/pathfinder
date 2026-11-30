// replay.cpp - compare the simulator against a real run.
//
// Reads a Geode log written by the mod (v0.2.1+), takes one attempt's "[trace]" lines, replays
// the same clicks in the simulator and prints the first step where position, velocity or
// ground state differ.
//
// For now the level must be empty (just the floor): object loading isn't written yet.
//
// Build: g++ -std=c++20 -O2 -ffp-contract=off tests/replay.cpp src/sim/*.cpp src/export/*.cpp -o replay
// Run:   ./replay "Geode_2026-11-29_21.06.59.log" [attempt number, default 1] [--export macro.txt]
//        ./replay --macro macro.txt [steps]     (just run a macro in the simulator, empty level)
#include "../src/sim/World.hpp"
#include "../src/export/Macro.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace pf;

struct Sample { int s; float dt, x, y; double vy; int g, g2, dead; std::string mode; bool node = false; };
struct Attempt {
    float startX = 0, startY = 105; double startVy = 0; int startGround = 1, startUpside = 0; float speed = 0.9f;
    std::map<int, std::vector<std::pair<bool,int>>> inputs;   // after step s: press/release, button
    std::vector<Sample> samples;
};

static const char* field(const std::string& line, const char* key) {
    const size_t at = line.find(key);
    return at == std::string::npos ? nullptr : line.c_str() + at + std::strlen(key);
}

static void hookRng(World& w) {
    w.p1.rng = [](void* c) { return static_cast<MsvcRand*>(c)->next(); };
    w.p1.rngCtx = &w.rng;
}

static int runMacro(const char* path, int steps) {
    Macro m;
    std::string err;
    if (!Macro::load(path, m, &err)) { std::printf("bad macro: %s\n", err.c_str()); return 2; }
    World w; w.link(); hookRng(w);
    w.tps = m.tps;
    SimPlayer& p = w.p1;
    p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
    const auto inputs = m.inputs();
    size_t next = 0;
    for (int s = 1; s <= steps && !p.isDead; ++s) {
        Input in = Input::None;
        while (next < inputs.size() && inputs[next].frame == s - 1) {
            if (inputs[next].player == 1) in = inputs[next].press ? Input::Press : Input::Release;
            ++next;
        }
        w.step(in);
    }
    std::printf("macro: %zu lines, %zu inputs, tps %d -> after %d steps x=%.9g y=%.9g dead=%d\n",
                m.frames.size(), inputs.size(), m.tps, steps, p.x, p.y, (int)p.isDead);
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: replay <geode log> [attempt] [--export macro.txt] | replay --macro macro.txt [steps]"); return 2; }
    if (std::strcmp(argv[1], "--macro") == 0) {
        if (argc < 3) { std::puts("usage: replay --macro macro.txt [steps]"); return 2; }
        return runMacro(argv[2], argc > 3 ? std::atoi(argv[3]) : 2400);
    }
    int want = 1;
    const char* exportPath = nullptr;
    for (int i = 2; i < argc; ++i) {
        if (std::strcmp(argv[i], "--export") == 0 && i + 1 < argc) exportPath = argv[++i];
        else want = std::atoi(argv[i]);
    }
    std::ifstream in(argv[1]);
    if (!in) { std::printf("can't open %s\n", argv[1]); return 2; }

    std::vector<Attempt> attempts;
    std::string line;
    while (std::getline(in, line)) {
        if (line.find("[trace]") == std::string::npos) continue;
        if (line.find("[trace] start") != std::string::npos) {
            Attempt a;
            if (auto v = field(line, " x=")) a.startX = std::strtof(v, nullptr);
            if (auto v = field(line, " y=")) a.startY = std::strtof(v, nullptr);
            if (auto v = field(line, " vy=")) a.startVy = std::strtod(v, nullptr);
            if (auto v = field(line, " g=")) a.startGround = std::atoi(v);
            if (auto v = field(line, " upside=")) a.startUpside = std::atoi(v);
            if (auto v = field(line, " speed=")) a.speed = std::strtof(v, nullptr);
            attempts.push_back(a);
            continue;
        }
        if (attempts.empty()) continue;
        Attempt& a = attempts.back();
        if (line.find("[trace] input") != std::string::npos) {
            const int s = std::atoi(field(line, "s="));
            const bool press = line.find(" press ") != std::string::npos;
            const char* b = field(line, press ? " press " : " release ");
            a.inputs[s].push_back({press, b ? std::atoi(b) : 1});
            continue;
        }
        if (auto v = field(line, "[trace] s=")) {
            Sample sm{};
            sm.s = std::atoi(v);
            sm.dt = std::strtof(field(line, " dt="), nullptr);
            // v0.2.3+ logs the live node position (nx/ny). Older logs only have +2704,
            // which the game copies from the node at the END of each frame, so it lags.
            if (auto nx = field(line, " nx=")) {
                sm.node = true;
                sm.x = std::strtof(nx, nullptr);
                sm.y = std::strtof(field(line, " ny="), nullptr);
            } else {
                sm.x = std::strtof(field(line, " x="), nullptr);
                sm.y = std::strtof(field(line, " y="), nullptr);
            }
            sm.vy = std::strtod(field(line, " vy="), nullptr);
            sm.g = std::atoi(field(line, " g="));
            sm.g2 = std::atoi(field(line, " g2="));
            sm.dead = std::atoi(field(line, " dead="));
            if (auto m = field(line, " mode=")) sm.mode.assign(m, 8);
            a.samples.push_back(sm);
        }
    }
    std::printf("%zu attempts in the log\n", attempts.size());
    if (want < 1 || want > (int)attempts.size()) { std::puts("no such attempt"); return 2; }
    const Attempt& a = attempts[want - 1];
    if (a.samples.empty()) { std::puts("that attempt has no trace steps"); return 2; }

    if (exportPath) {
        Macro m;
        m.tps = (int)(60.0f / a.samples[0].dt + 0.5f);
        bool held = false;
        for (const auto& [s, list] : a.inputs) {
            for (auto [press, button] : list) if (button == 1) held = press;
            m.record(s, held, false);
        }
        if (!m.save(exportPath)) { std::printf("can't write %s\n", exportPath); return 2; }
        std::printf("wrote %s (%zu lines)\n", exportPath, m.frames.size());
    }

    World w;
    w.link();
    hookRng(w);
    SimPlayer& p = w.p1;
    p.x = a.startX; p.y = a.startY; p.yVelocity = a.startVy;
    p.isOnGround = p.isOnGround2 = a.startGround != 0;
    p.isUpsideDown = a.startUpside != 0;
    p.playerSpeed = a.speed;
    w.tps = (int)(60.0f / a.samples[0].dt * 1.0f + 0.5f);
    std::printf("attempt %d: %zu steps, %zu input steps, tps %d\n", want, a.samples.size(), a.inputs.size(), w.tps);

    int presses = 0;
    // pos[k] = sim position after k steps (pos[0] = start).
    std::vector<std::pair<float, float>> pos{{p.x, p.y}};
    int lastSync = 0;     // old logs: the frame end the game's +2704 was last copied at
    for (const Sample& sm : a.samples) {
        Input inp = Input::None;
        auto it = a.inputs.find(sm.s - 1);
        if (it != a.inputs.end())
            for (auto [press, button] : it->second)
                if (button == 1) { inp = press ? Input::Press : Input::Release; if (press) ++presses; }
        w.step(inp);
        pos.push_back({p.x, p.y});

        bool posOk;
        if (sm.node) {
            posOk = p.x == sm.x && p.y == sm.y;
        } else {
            // +2704 holds the position from the last frame end (one of the earlier steps).
            posOk = false;
            for (int k = lastSync; k < (int)pos.size() - 1; ++k)
                if (pos[k].first == sm.x && pos[k].second == sm.y) { lastSync = k; posOk = true; }
        }
        const bool same = posOk && p.yVelocity == sm.vy &&
                          (int)p.isOnGround == sm.g && (int)p.isDead == sm.dead;
        if (!same) {
            std::printf("FIRST DIFFERENCE at step %d (after %d clicks)%s:\n", sm.s, presses,
                        sm.node ? "" : " [old log: game x/y is the last frame end]");
            std::printf("  game: x=%.9g y=%.9g vy=%.17g ground=%d ground2=%d dead=%d mode=%s\n",
                        sm.x, sm.y, sm.vy, sm.g, sm.g2, sm.dead, sm.mode.c_str());
            std::printf("  sim : x=%.9g y=%.9g vy=%.17g ground=%d ground2=%d dead=%d\n",
                        p.x, p.y, p.yVelocity, (int)p.isOnGround, (int)p.isOnGround2, (int)p.isDead);
            if (!sm.node)
                std::printf("  sim one step earlier: x=%.9g y=%.9g\n", pos[pos.size() - 2].first, pos[pos.size() - 2].second);
            return 1;
        }
    }
    std::printf("MATCH: all %zu steps identical (%d clicks)%s\n", a.samples.size(), presses,
                a.samples[0].node ? "" : " [old log: x/y checked at frame ends]");
    return 0;
}
