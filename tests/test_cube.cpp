// Smoke tests for the sim (no game needed).
// Build: g++ -std=c++20 -ffp-contract=off tests/test_cube.cpp src/sim/Player.cpp src/sim/Collision.cpp
#include "../src/sim/World.hpp"
#include <cstdio>
#include <cmath>

using namespace pf;

static void hook(World& w, SimPlayer& p) {
    w.link();
    p.rng = [](void* c) { return static_cast<MsvcRand*>(c)->next(); };
    p.rngCtx = &w.rng;
}

// One GD step through World::step. Inputs set with press()/release() apply on the next step.
static Input pending = Input::None;
static void press()   { pending = Input::Press; }
static void release() { pending = Input::Release; }
static void step(World& w, SimPlayer&, float) { w.step(pending); pending = Input::None; }

int main() {
    const float dt = 0.25f;   // 240 TPS
    int fails = 0;

    // 1) Cube jump on flat ground, using the real floor logic from checkCollisions.
    {
        World w; SimPlayer& p = w.p1; hook(w, p);
        p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
        press();
        float apex = p.y; int t = 0; bool left = false;
        for (; t < 2000; ++t) {
            if (t == 1) release();
            step(w, p, dt);
            if (p.y > 105.f) left = true;
            if (p.y > apex) apex = p.y;
            if (left && p.isOnGround) break;
        }
        std::printf("cube: airtime %d steps (%.3f s), apex %.3f above floor\n", t + 1, (t + 1) / 240.0, apex - 105.f);
        if (!(left && t < 2000 && apex > 50.f)) { std::puts("  FAIL"); ++fails; }
    }

    // 2) Holding jump keeps the cube bouncing (it re-jumps on landing).
    {
        World w; SimPlayer& p = w.p1; hook(w, p);
        p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
        press();
        int jumps = 0; bool wasGround = true;
        for (int t = 0; t < 240 * 2; ++t) {
            step(w, p, dt);
            if (wasGround && !p.isOnGround) ++jumps;
            wasGround = p.isOnGround;
        }
        std::printf("cube held 2 s: %d jumps\n", jumps);
        if (jumps < 3) { std::puts("  FAIL"); ++fails; }
    }

    // 3) Ship: holding rises to the corridor ceiling and stays there without dying.
    {
        World w; SimPlayer& p = w.p1; hook(w, p);
        p.isShip = true; p.y = 105.f;
        press();
        for (int t = 0; t < 240 * 3; ++t) step(w, p, dt);
        std::printf("ship held 3 s: y %.3f (ceiling %.3f), dead %d\n", p.y, w.getMaxPortalY() - 15.f, (int)p.isDead);
        if (p.isDead || p.y < 300.f) { std::puts("  FAIL"); ++fails; }
    }

    // 4) A spike on the floor: running into it kills; some jump timings clear it.
    //    Spike hitbox 6x12 is a placeholder until real object hitboxes are loaded.
    {
        auto run = [&](int jumpStep) {
            World w; SimPlayer& p = w.p1; hook(w, p);
            p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
            SimObject spike; spike.uniqueId = 1; spike.type = ObjType::Hazard;
            spike.x = 300.f; spike.y = 96.f; spike.width = 6.f; spike.height = 12.f;
            w.objects.push_back(spike);
            for (int t = 0; t < 400; ++t) {
                if (t == jumpStep) press();
                if (t == jumpStep + 1) release();
                step(w, p, dt);
                if (p.isDead) return false;
            }
            return true;
        };
        const bool diesWithoutJump = !run(-10);
        int first = -1, last = -1, count = 0;
        for (int j = 0; j < 400; ++j) if (run(j)) { if (first < 0) first = j; last = j; ++count; }
        std::printf("spike: dies without jumping %d; %d jump steps survive (steps %d-%d)\n",
                    (int)diesWithoutJump, count, first, last);
        if (!diesWithoutJump || first < 0) { std::puts("  FAIL"); ++fails; }
    }

    // 5) Blocks: running into one kills; jumping onto it lands on top (y = 135 for a block at y 105).
    {
        auto run = [&](int jumpStep, float& endY, int& landedOnBlock) {
            World w; SimPlayer& p = w.p1; hook(w, p);
            p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
            for (int i = 0; i < 20; ++i) {                    // a 20-block-long platform, 1 block tall
                SimObject b; b.uniqueId = 10 + i; b.type = ObjType::Solid;
                b.x = 300.f + 30.f * i; b.y = 105.f;
                w.objects.push_back(b);
            }
            landedOnBlock = 0;
            for (int t = 0; t < 500; ++t) {
                if (t == jumpStep) press();
                if (t == jumpStep + 1) release();
                step(w, p, dt);
                if (p.isDead) return false;
                if (p.isOnGround && p.y > 130.f) landedOnBlock = 1;
            }
            endY = p.y;
            return true;
        };
        float y = 0; int on = 0;
        const bool diesIntoBlock = !run(-10, y, on);
        int good = 0, first = -1; float gy = 0;
        for (int j = 0; j < 260; ++j) { float ey; int o2; if (run(j, ey, o2) && o2) { ++good; if (first < 0) { first = j; gy = ey; } } }
        std::printf("block: dies running into it %d; %d jump steps land on top (first %d, standing at y %.3f)\n",
                    (int)diesIntoBlock, good, first, gy);
        if (!diesIntoBlock || good == 0 || gy != 135.f) { std::puts("  FAIL"); ++fails; }
    }

    // 6) Ship portal: the cube turns into a ship.
    {
        World w; SimPlayer& p = w.p1; hook(w, p);
        p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
        SimObject portal; portal.uniqueId = 99; portal.type = ObjType::ShipPortal;
        portal.x = 150.f; portal.y = 120.f; portal.width = 34.f; portal.height = 86.f;
        w.objects.push_back(portal);
        for (int t = 0; t < 200; ++t) step(w, p, dt);
        std::printf("ship portal: isShip %d, dead %d\n", (int)p.isShip, (int)p.isDead);
        if (!p.isShip || p.isDead) { std::puts("  FAIL"); ++fails; }
    }

    // 7) A ship portal placed high up moves the corridor: portal y 400 -> floor 240, ceiling 540.
    {
        World w; SimPlayer& p = w.p1; hook(w, p);
        p.y = 400.f; p.isShip = true;
        SimObject portal; portal.uniqueId = 98; portal.type = ObjType::ShipPortal;
        portal.x = 60.f; portal.y = 400.f; portal.width = 34.f; portal.height = 86.f;
        w.objects.push_back(portal);
        p.isShip = false; p.isOnGround = false;
        press();
        for (int t = 0; t < 240 * 3; ++t) step(w, p, dt);
        std::printf("high ship portal: corridor %.1f-%.1f, ship y %.3f, dead %d\n",
                    w.getMinPortalY(), w.getMaxPortalY(), p.y, (int)p.isDead);
        if (w.getMinPortalY() != 240.f || w.getMaxPortalY() != 540.f || p.isDead || p.y != 525.f) { std::puts("  FAIL"); ++fails; }
    }

    // 8) Yellow orb: a falling cube clicks while touching it and gets a full jump in mid-air.
    {
        World w; SimPlayer& p = w.p1; hook(w, p);
        p.y = 300.f; p.isOnGround = p.isOnGround2 = false;
        SimObject orb; orb.uniqueId = 50; orb.type = ObjType::YellowJumpRing;
        orb.x = 20.f; orb.y = 295.f; orb.width = 36.f; orb.height = 36.f;
        w.objects.push_back(orb);
        float vy = 0.f;
        for (int t = 0; t < 6; ++t) {
            if (t == 2) press();
            step(w, p, dt);
            if (t == 2) vy = (float)p.yVelocity;
        }
        std::printf("yellow orb: used %d, y velocity after click %.3f\n", (int)p.hasEverHitRing, vy);
        if (!p.hasEverHitRing || !(vy > 10.f)) { std::puts("  FAIL"); ++fails; }
    }

    // 9) Dash orb: a flat dash orb keeps the cube level; one turned 45 degrees sends it up at 45.
    {
        auto dash = [&](float rot, float& dy10) {
            World w; SimPlayer& p = w.p1; hook(w, p);
            p.y = 300.f; p.isOnGround = p.isOnGround2 = false;
            SimObject orb; orb.uniqueId = 51; orb.type = ObjType::DashRing;
            orb.x = 20.f; orb.y = 295.f; orb.width = 36.f; orb.height = 36.f; orb.rotation = rot;
            w.objects.push_back(orb);
            float y0 = 0.f;
            for (int t = 0; t < 14; ++t) {
                if (t == 2) press();
                step(w, p, dt);
                if (t == 3) y0 = p.y;
            }
            dy10 = p.y - y0;
            return p.isDashing;
        };
        float flat = 0.f, up = 0.f;
        const bool d1 = dash(0.f, flat), d2 = dash(-45.f, up);
        std::printf("dash orb: dashing %d/%d, y change over 10 steps flat %.3f, at -45 deg %.3f (x moves %.3f)\n",
                    (int)d1, (int)d2, flat, up, 10 * 0.9 * 5.7700018882751465 * 0.25);
        if (!d1 || !d2 || std::fabs(flat) > 0.001f || !(up > 12.f && up < 13.5f)) { std::puts("  FAIL"); ++fails; }
    }

    // 10) Hitbox sizes per portal: wave 10, spider 27, mini cube 18, back to cube 30.
    {
        auto through = [&](ObjType type) {
            World w; SimPlayer& p = w.p1; hook(w, p);
            p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
            SimObject portal; portal.uniqueId = 60; portal.type = type;
            portal.x = 40.f; portal.y = 120.f; portal.width = 34.f; portal.height = 86.f;
            w.objects.push_back(portal);
            for (int t = 0; t < 40; ++t) step(w, p, dt);
            return p.rect();
        };
        const Rect wave = through(ObjType::WavePortal), spider = through(ObjType::SpiderPortal),
                   mini = through(ObjType::MiniSizePortal);
        std::printf("hitboxes: wave %.0fx%.0f, spider %.0fx%.0f, mini cube %.0fx%.0f\n",
                    wave.w, wave.h, spider.w, spider.h, mini.w, mini.h);
        if (wave.w != 10.f || spider.w != 27.f || mini.w != 18.f) { std::puts("  FAIL"); ++fails; }
    }

    // 11) Pads, checked against the real game (v0.2.2 log): first launch velocity, the
    //     next step's velocity, and how far the cube rises in that step.
    {
        struct Case { ObjType type; const char* name; double vy0, vy1; float dy1; bool upside; };
        const Case cases[] = {
            {ObjType::YellowJumpPad, "yellow pad", 16.0, 15.784, 3.5514f, false},
            {ObjType::PinkJumpPad,   "pink pad",   10.4, 10.184, 0.f,     false},
            {ObjType::RedJumpPad,    "red pad",    20.0, 19.784, 0.f,     false},
            {ObjType::GravityPad,    "gravity pad", 6.4,  6.616, 1.4886f, true},
        };
        for (const Case& c : cases) {
            World w; SimPlayer& p = w.p1; hook(w, p);
            p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
            SimObject pad; pad.uniqueId = 70; pad.type = c.type;
            pad.x = 40.f; pad.y = 93.f; pad.width = 30.f; pad.height = 8.f;
            w.objects.push_back(pad);
            int t = 0;
            while (t < 120 && p.yVelocity == 0.0) { step(w, p, dt); ++t; }
            const double vy0 = p.yVelocity; const float y0 = p.y; const bool up = p.isUpsideDown;
            step(w, p, dt);
            const double vy1 = p.yVelocity; const float dy = p.y - y0;
            std::printf("%s: launch %.6g, next %.6g, rise %.4f, upside down %d\n", c.name, vy0, vy1, dy, (int)up);
            const bool ok = std::fabs(vy0 - c.vy0) < 1e-9 && std::fabs(vy1 - c.vy1) < 1e-9 && up == c.upside &&
                            (c.dy1 == 0.f || std::fabs(dy - c.dy1) < 1e-4f);
            if (!ok) { std::puts("  FAIL"); ++fails; }
        }
    }

    // 12) Dual and solo portals; a linked teleport portal (747) moves the cube up by the offset.
    {
        World w; SimPlayer& p = w.p1; hook(w, p);
        p.y = 105.f; p.isOnGround = p.isOnGround2 = true;
        SimObject d; d.uniqueId = 80; d.type = ObjType::DualPortal; d.x = 40.f; d.y = 120.f; d.width = 34.f; d.height = 86.f;
        SimObject s; s.uniqueId = 81; s.type = ObjType::SoloPortal; s.x = 200.f; s.y = 120.f; s.width = 34.f; s.height = 86.f;
        w.objects.push_back(d); w.objects.push_back(s);
        bool sawDual = false, mirrored = false;
        for (int t = 0; t < 200; ++t) {
            step(w, p, dt);
            if (w.isDual && !sawDual) { sawDual = true; mirrored = w.p2.isUpsideDown && !p.isUpsideDown; }
        }
        std::printf("dual: turned on %d, player 2 mirrored %d, solo again %d\n", (int)sawDual, (int)mirrored, (int)!w.isDual);
        if (!sawDual || !mirrored || w.isDual) { std::puts("  FAIL"); ++fails; }

        World t; SimPlayer& q = t.p1; hook(t, q);
        q.y = 105.f; q.isOnGround = q.isOnGround2 = true;
        SimObject in; in.uniqueId = 90; in.objectId = 747; in.type = ObjType::TeleportPortal;
        in.x = 40.f; in.y = 120.f; in.width = 25.f; in.height = 75.f; in.targetUid = 91;
        SimObject out; out.uniqueId = 91; out.objectId = 749; out.type = ObjType::Decoration; out.x = 40.f; out.y = 300.f;
        t.objects.push_back(in); t.objects.push_back(out);
        float before = 0.f, after = 0.f;
        for (int k = 0; k < 60 && after == 0.f; ++k) { before = q.y; step(t, q, dt); if (q.y - before > 100.f) after = q.y; }
        std::printf("teleport 747: y %.1f -> %.1f\n", before, after);
        if (!(after > 280.f && after < 320.f)) { std::puts("  FAIL"); ++fails; }
    }

    std::printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails;
}
