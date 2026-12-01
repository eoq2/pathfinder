// Macro.cpp - read and write the export format (see Macro.hpp).
#include "Macro.hpp"
#include <cstdio>
#include <fstream>
#include <sstream>

namespace pf {

void Macro::record(int frame, bool p1, bool p2) {
    if (!frames.empty() && frames.back().frame == frame) {
        frames.back().p1 = p1;
        frames.back().p2 = p2;
        // drop it again if it no longer changes anything
        const bool prevP1 = frames.size() > 1 ? frames[frames.size() - 2].p1 : false;
        const bool prevP2 = frames.size() > 1 ? frames[frames.size() - 2].p2 : false;
        if (prevP1 == p1 && prevP2 == p2) frames.pop_back();
        return;
    }
    const bool lastP1 = frames.empty() ? false : frames.back().p1;
    const bool lastP2 = frames.empty() ? false : frames.back().p2;
    if (lastP1 == p1 && lastP2 == p2) return;
    frames.push_back({frame, p1, p2});
}

MacroFrame Macro::stateAt(int frame) const {
    MacroFrame s{frame, false, false};
    for (const MacroFrame& f : frames) {
        if (f.frame > frame) break;
        s.p1 = f.p1;
        s.p2 = f.p2;
    }
    return s;
}

std::vector<MacroInput> Macro::inputs() const {
    std::vector<MacroInput> out;
    bool p1 = false, p2 = false;
    for (const MacroFrame& f : frames) {
        if (f.p1 != p1) out.push_back({f.frame, 1, f.p1});   // 0 counts as a release only after a 1
        if (f.p2 != p2) out.push_back({f.frame, 2, f.p2});
        p1 = f.p1;
        p2 = f.p2;
    }
    return out;
}

std::string Macro::toString() const {
    std::string out = std::to_string(tps) + "\n";
    char buf[48];
    for (const MacroFrame& f : frames) {
        std::snprintf(buf, sizeof(buf), "%d %d %d\n", f.frame, f.p1 ? 1 : 0, f.p2 ? 1 : 0);
        out += buf;
    }
    return out;
}

bool Macro::parse(const std::string& text, Macro& out, std::string* error) {
    out = Macro{};
    std::istringstream in(text);
    std::string line;
    int lineNo = 0;
    bool haveTps = false;
    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.find_first_not_of(" \t") == std::string::npos) continue;
        std::istringstream ls(line);
        if (!haveTps) {
            if (!(ls >> out.tps) || out.tps <= 0) {
                if (error) *error = "line " + std::to_string(lineNo) + ": expected the TPS";
                return false;
            }
            haveTps = true;
            continue;
        }
        MacroFrame f;
        int a = 0, b = 0;
        if (!(ls >> f.frame >> a >> b) || (a != 0 && a != 1) || (b != 0 && b != 1)) {
            if (error) *error = "line " + std::to_string(lineNo) + ": expected \"frame p1 p2\" with 0 or 1";
            return false;
        }
        if (!out.frames.empty() && f.frame <= out.frames.back().frame) {
            if (error) *error = "line " + std::to_string(lineNo) + ": frames must go up";
            return false;
        }
        f.p1 = a == 1;
        f.p2 = b == 1;
        out.frames.push_back(f);
    }
    if (!haveTps) { if (error) *error = "empty file"; return false; }
    return true;
}

bool Macro::save(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << toString();
    return (bool)f;
}

bool Macro::load(const std::string& path, Macro& out, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (error) *error = "can't open " + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    return parse(ss.str(), out, error);
}

} // namespace pf
