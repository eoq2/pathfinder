// Collision.cpp - port of GJBaseGameLayer::checkCollisions (GD 2.2081 Windows, 0x1402137F0).
// Pseudocode: docs/re/pseudo/GJBaseGameLayer_checkCollisions.txt (line numbers below refer to it).
//
// Ported here: the per-step resets, the floor, the level ceiling, the ship/ufo/ball/wave
// corridor ("portal bounds") and the two-step out-of-bounds death.
// Still TODO: section grid + collisionCheckObjects, the solid loop (collidedWithObject),
// hazards, and postCollision.
#include "World.hpp"
#include <algorithm>
#include <cmath>

namespace pf {

void World::destroyPlayer(SimPlayer& p, int objectId) {
    // The anti-cheat spike (GJBaseGameLayer::m_anticheatSpike) sits on the player at the start of
    // an attempt; the game checks that touching it reaches destroyPlayer, but nobody dies.
    // TODO: exact PlayLayer::destroyPlayer 0x1403B39D0.
    if (SimObject* o = findObject(objectId)) if (o->isAnticheatSpike) return;

    if (p.isDead) return;
    p.isDead = true;
    if (&p == &p1) p1Died = true; else p2Died = true;
}

int World::checkCollisions(SimPlayer& p, float dt, bool ignoreDamage) {
    stepDt = dt;
    // Lines 121-136: per-step resets.
    const bool teleported = p.wasTeleported;                       // v7
    p.wasTeleported = false;
    p.collidedTopMinY = p.collidedBottomMaxY = p.collidedLeftMaxX = p.collidedRightMinX = 0.0;
    p.wasOnSlope = p.isOnSlope;
    p.isOnSlope = false;
    p.isOnGround4 = p.isOnGround2;
    if (p.isOnGround2 && !p.platformerMovingLeft && !p.platformerMovingRight && p.wallJumpCount > 0) {
        p.wallJumpCount = 0;
        p.wallJumpTime = p.totalTime;
    }
    slopeBookkeeping(p);                                           // lines 137-153 (Slope.cpp)

    // Lines 154-160: floor height for this player size.
    const float size = p.playerSize;                               // v13
    float miniOffset = 0.f;                                        // v11
    if (p.vehicleSize != 1.0f) miniOffset = (float)((float)(1.0f - p.vehicleSize) * size) * 0.5f;
    const float half = size * 0.5f;                                // v14
    const float floorY = (float)(size * 0.5f + 90.0f) - miniOffset; // v15

    const bool flyingish = p.isShip || p.isBird || p.isDart || p.isSwing || p.isBall || p.isSpider;
    const bool hasBounds = !noPortalBounds && (flyingish || isDual);  // v16

    const bool wasOut = p.outOfBoundsLastStep;                     // v117
    p.outOfBoundsLastStep = false;
    bool out = false;                                              // v17

    // Lines 172-186: left edge of the level.
    if (isPlatformerLevel) {
        if (p.x < -30.0f) { p.platformerXVelocity = 0.0; p.x = -30.0f; }
    } else if (p.isGoingLeft) {
        out = p.x < -30.0f;
    }

    // Lines 187-225: floor and level ceiling.
    if (floorY <= p.y || hasBounds) {
        if (p.y > (float)(miniOffset + levelTopY)) out = true;
    } else if (p.isUpsideDown) {
        // Upside down and below the floor: safe for 0.1 s after a gravity flip.
        if (p.lastFlipTime != 0.0 && p.totalTime - p.lastFlipTime < 0.10000000149011612) {
            p.y = floorY;
            p.hitGround(false, 0, true);
            p.updateCollide(CollideDir::Top, 0);
            p.isOnGround2 = false;
            return 0;
        }
        out = true;
    } else if (!p.isRising) {
        p.y = floorY;
        p.hitGround(false, 0, false);
        p.updateCollide(CollideDir::Bottom, 0);
    }

    // Lines 226-380: the corridor between portal bounds (ship, ufo, wave, swing, ball, spider, dual).
    if (hasBounds && !teleported) {
        const float maxY = getMaxPortalY();                        // v30
        const float minY = getMinPortalY();                        // v31
        const float boundsMoved = maxY - prevMaxPortalY;           // v32
        const bool shipHolding = p.isShip && p.jumpBuffered;       // v116
        const float ceilY = (float)(maxY - half) + miniOffset;     // v34
        const float flrY = (float)(half + minY) - miniOffset;      // v35
        const bool shipOrWave = p.isShip || p.isDart;
        const bool modeAllowsTouch = flyingish || p.stateHitHead > 0;

        if (p.y <= ceilY) {
            if (flrY <= p.y) goto bounds_done;                     // inside the corridor
            // ---- below the corridor floor (lines 240-314)
            if (p.wasOnSlope && (float)(flrY - (float)(size * 0.5f)) > p.y) { out = true; goto bounds_done; }
            bool hitHead;                                          // v47
            float keepVel;                                         // v50
            bool restore = false;                                  // v51
            if (modeAllowsTouch || !p.isUpsideDown) {
                hitHead = false;
                keepVel = (float)p.yVelocity;
                if (!p.isUpsideDown && (!shipOrWave || !p.stateRingJump) && boundsMoved != 0.0f) restore = true;
            } else {
                // upside-down cube/robot touching the floor = head hit, deadly unless mode just changed
                hitHead = true;
                const double flip = p.lastFlipTime;
                if (flip == 0.0 || p.totalTime - flip >= 0.20000000298023224) {
                    const double gm = p.gameModeChangedTime;
                    if (gm == 0.0 || p.totalTime - gm >= 0.20000000298023224) { out = true; goto bounds_done; }
                }
                keepVel = (float)p.yVelocity;
            }
            float lift = 0.f;                                      // v52
            if (!hitHead && shipOrWave && p.stateRingJump && cameraZoom != targetCameraZoom) lift = 1.0f;
            p.y = lift + flrY;
            if (hitHead) { p.yVelocity = 0.0; p.isOnGround2 = false; p.isOnGround = false; }
            else if ((!p.isShip && !p.isSwing) || p.yVelocity < 0.0) p.hitGround(false, 0, p.isUpsideDown);
            p.updateCollide(p.isUpsideDown ? CollideDir::Top : CollideDir::Bottom, 0);
            if ((restore && p.yVelocity > keepVel) || (p.isUpsideDown && shipHolding && boundsMoved < 0.0f))
                p.setYVelocity(keepVel, 0);
            p.wasOnSlope = false;
        } else {
            // ---- above the corridor ceiling (lines 316-380)
            if (p.wasOnSlope && p.y > (float)(half + ceilY)) { out = true; goto bounds_done; }
            bool hitHead;                                          // v36
            float keepVel;                                         // v39
            bool restore = false;                                  // v40
            if (modeAllowsTouch || p.isUpsideDown) {
                hitHead = false;
                keepVel = (float)p.yVelocity;
                if (p.isUpsideDown && (!shipOrWave || !p.stateRingJump) && boundsMoved != 0.0f) restore = true;
            } else {
                hitHead = true;
                const double flip = p.lastFlipTime;
                if (flip == 0.0 || p.totalTime - flip >= 0.20000000298023224) {
                    const double gm = p.gameModeChangedTime;
                    if (gm == 0.0 || p.totalTime - gm >= 0.20000000298023224) { out = true; goto bounds_done; }
                }
                keepVel = (float)p.yVelocity;
            }
            p.y = ceilY;
            if (hitHead) { p.yVelocity = 0.0; p.isOnGround2 = false; p.isOnGround = false; }
            else if (p.yVelocity > 0.0) p.hitGround(false, 0, !p.isUpsideDown);
            p.updateCollide(p.isUpsideDown ? CollideDir::Bottom : CollideDir::Top, 0);
            if ((restore && keepVel > p.yVelocity) || (!p.isUpsideDown && shipHolding && boundsMoved > 0.0f)) {
                double v = keepVel;
                const double whole = (double)(int)v;
                if (v != whole) v = std::round((v - whole) * 1000.0) / 1000.0 + whole;
                p.yVelocity = v;
            }
            p.wasOnSlope = false;
        }
    }
bounds_done:

    // Lines 384-391: out of bounds kills only on the second step in a row.
    if (wasOut && out) {
        if (!ignoreDamage) destroyPlayer(p, 0);
        return 1;
    }
    p.outOfBoundsLastStep = out;

    // Lines 392-512: objects in the 3x3 sections around the player -> collisionCheckObjects.
    // GD keeps a sorted section grid; until that is ported we pick the same objects by
    // section index (same result, slower). Sort order inside a section: TODO (comparator 0x140205210).
    solids.clear();
    hazards.clear();
    if (!sections.empty()) {
        // The game's loop: x sections outside, y inside, one collisionCheckObjects call each.
        const float px = p.x, py = p.y;
        const float fx = px > 0.f ? (px < 10000000.f ? px * sectionScaleX : sectionScaleX * 10000000.f) : 0.f;
        const float fy = py > 0.f ? (py < 10000000.f ? py * sectionScaleY : sectionScaleY * 10000000.f) : 0.f;
        const int sx = (int)fx, sy = (int)fy;
        const long long nx = (long long)sections.size();
        long long x0 = sx - 1 >= 0 ? sx - 1 : 0;
        long long x1 = sx + 1; if (x1 >= nx - 1) x1 = nx - 1;
        const long long y0 = sy - 1 >= 0 ? sy - 1 : 0;
        std::vector<SimObject*> list;
        for (long long ix = x0; ix <= x1; ++ix) {
            const auto& col = sections[(size_t)ix];
            long long y1 = sy + 1; if (y1 >= (long long)col.size() - 1) y1 = (long long)col.size() - 1;
            for (long long iy = y0; iy <= y1; ++iy) {
                const auto& sec = col[(size_t)iy];
                if (sec.empty()) continue;
                list.clear();
                for (int idx : sec) list.push_back(&objects[idx]);
                collisionCheckObjects(p, list);
            }
        }
        if (!extraCheck.empty()) {
            list.clear();
            for (int idx : extraCheck) list.push_back(&objects[idx]);
            collisionCheckObjects(p, list);
        }
    } else {
        // Small test worlds: same sections, built from positions. Each section in the game's
        // order: by unique id (comparator 0x140205210), x sections outside, y inside.
        const int sx = p.x > 0.f ? (int)(p.x < 10000000.f ? p.x * sectionScaleX : sectionScaleX * 10000000.f) : 0;
        const int sy = p.y > 0.f ? (int)(p.y < 10000000.f ? p.y * sectionScaleY : sectionScaleY * 10000000.f) : 0;
        std::vector<SimObject*> sec;
        for (int ix = sx - 1 < 0 ? 0 : sx - 1; ix <= sx + 1; ++ix) {
            for (int iy = sy - 1 < 0 ? 0 : sy - 1; iy <= sy + 1; ++iy) {
                sec.clear();
                for (SimObject& o : objects) {
                    const int ox = o.x > 0.f ? (int)(o.x * sectionScaleX) : 0;
                    const int oy = o.y > 0.f ? (int)(o.y * sectionScaleY) : 0;
                    if (ox == ix && oy == iy) sec.push_back(&o);
                }
                if (sec.empty()) continue;
                std::sort(sec.begin(), sec.end(), [](SimObject* a, SimObject* b) { return a->uniqueId < b->uniqueId; });
                collisionCheckObjects(p, sec);
            }
        }
    }

    // Lines 513-585: solids, last one first.
    Rect pr = p.rect();
    for (int i = (int)solids.size() - 1; i >= 0; --i) {
        SimObject* o = solids[i];
        if (o->disabled) continue;
        // Lines 536-566: moving-platform special case (+1544/+1624, object +1176)  TODO
        const Rect r = o->rect();
        if (r.minX() <= pr.maxX() && pr.minX() <= r.maxX() && r.minY() <= pr.maxY() && pr.minY() <= r.maxY()) {
            p.collidedWithObject(dt, o, nullptr, false);                    // 0x1403919B0
            pr = p.rect();
        }
    }

    // Lines 601-654: hazards (rectangle or circle, then the oriented boxes for rotated ones).
    pr = p.rect();
    for (SimObject* o : hazards) {
        if (o->disabled) continue;
        bool hit;
        if (o->radius <= 0.f) {
            const Rect r = o->rect();
            hit = !(r.minX() > pr.maxX() || pr.minX() > r.maxX() || r.minY() > pr.maxY() || pr.minY() > r.maxY());
        } else {
            hit = playerCircleCollision(p, *o);
        }
        if (!hit) continue;
        // LABEL_221: rotated hazards also need both oriented boxes to overlap.
        if (o->hasOrientedBox && (!circleDistanceMode463 || o->radius <= 0.f)) {
            const OBB2D ob = o->orientedBox(), pb = p.orientedBox();
            if (!(ob.overlaps1Way(pb) && pb.overlaps1Way(ob))) continue;
        }
        if (!ignoreDamage) destroyPlayer(p, o->uniqueId);
        return 1;
    }

    // Line 611
    p.postCollision(dt, isHalfTick);
    return 0;
}

} // namespace pf
