// Rings.cpp - orbs and pads (GD 2.2081 Windows).
//   PlayerObject::ringJump            0x140398C00  (docs/re/pseudo/PlayerObject_ringJump.txt)
//   GJBaseGameLayer::playerTouchedRing 0x140217E40
//   GJBaseGameLayer::bumpPlayer        0x1402179D0  (pads; the velocity part is PlayerObject::bumpPlayer, TODO)
#include "World.hpp"
#include <algorithm>
#include <cmath>

namespace pf {

void SimPlayer::ringJump(SimObject* ring, bool /*skipCheck*/) {
    if (isDead || !ring) return;
    if (ringsUsedThisClick.count(ring->uniqueId)) return;        // one use per click

    const ObjType type = ring->type;
    const bool normalRing = type != ObjType::CustomRing && type != ObjType::TeleportOrb;   // v13

    // Lines 135-143: needs a click this step, no dash, and one ring per kind per click.
    if (!stateRingJump2 || isDashing || !stateJumpBuffered) return;
    if ((touchedRing || !normalRing) &&
        (touchedCustomRing || type != ObjType::CustomRing) &&
        (touchedGravityPortal || type != ObjType::TeleportOrb)) return;

    if (ring->reverses1796) reversePlayer(ring);
    ringJumped = true;
    ringsUsedThisClick.insert(ring->uniqueId);
    event(8);
    if (type == ObjType::CustomRing) touchedCustomRing = true;
    else if (type == ObjType::TeleportOrb) touchedGravityPortal = true;   // +2445 doubles as "teleport orb used"
    else touchedRing = true;
    touchingRings.erase(std::remove(touchingRings.begin(), touchingRings.end(), ring), touchingRings.end());
    if (normalRing) padRingRelated = true;

    auto layerFlip = [&](bool flip) {
        if (world) world->flipGravity(*this, flip, true);
        else flipGravity(flip, true);
    };

    switch (type) {
    case ObjType::CustomRing:
        // Lines 174-226: spawns/toggles a group (trigger orb).  TODO with triggers
        if (flag3141) stateRingJump = false;
        break;
    case ObjType::TeleportOrb:
        if (world) world->teleportPlayer(*ring, *this);
        stateRingJump = false;
        break;
    case ObjType::SpiderOrb: {
        // Lines 230-250: flip to face the orb's direction, then the spider teleport-jump.
        const bool faces = isSideways ? false /*isFacingLeft TODO*/ : false /*isFacingDown TODO*/;
        if (faces != isUpsideDown) flipGravity(!isUpsideDown, true);
        spiderTestJump(false);
        break;
    }
    case ObjType::DashRing:
        event(41);
        startDashing(ring);
        break;
    case ObjType::GravityDashRing:
        layerFlip(!isUpsideDown);
        event(42);
        startDashing(ring);
        break;
    case ObjType::DropRing: {                                     // black orb (lines 316-356)
        stateRingJump = false;
        const int s = isUpsideDown ? -1 : 1;
        float v = (float)s * -15.0f;
        if (isShip || isBird || isDart || isSwing) {
            v = (float)s * -14.0f;
            if (isBird) v = v * 0.8f;
        } else if (!isRobot && isSpider) {
            v = v * 1.1f;
        }
        setYVelocity(v, 0);
        hasEverHitRing = true;
        boostActive = true;
        if (isBall || isSwing) jumpBuffered = false;
        break;
    }
    default: {                                                    // jump orbs (lines 358-585)
        stateRingJump = false;
        isRising = true;
        isOnGround2 = false;
        isOnGround = false;
        const float sizeMul = (vehicleSize != 1.0f) ? 0.8f : 1.0f; // v36
        float jv = (float)jumpVelocity;                           // v37
        if (type == ObjType::GravityRing) jv = jv * 0.8f;
        else if (type == ObjType::GreenRing) { if (isShip) jv = jv * 0.7f; }
        else if (type == ObjType::PinkJumpRing) {
            if (isShip) jv = jv * 0.37f; else if (isBird) jv = jv * 0.42f;
            else if (isBall) jv = jv * 0.77f; else jv = jv * 0.72f;
        } else if (type == ObjType::RedJumpRing) {
            if (isShip) { if (vehicleSize != 1.0f) jv = jv * 1.4f; }
            else if (isBird) jv = jv * (vehicleSize == 1.0f ? 1.02f : 1.36f);
            else if (isBall) jv = jv * 1.34f;
            else if (isRobot) jv = jv * 1.28f;
            else if (isSpider) jv = jv * 1.34f;
            else jv = jv * 1.38f;
        } else if (isRobot) jv = jv * 0.9f;
        if (type == ObjType::GreenRing) layerFlip(!isUpsideDown);  // green: flip first
        const int s = isUpsideDown ? -1 : 1;
        setYVelocity((float)((float)((float)s * jv) * sizeMul), 0);
        if (!isBall && !isLocked && !isDashing) { isRotating = false; flag1640 = false; rotateSpeed = 0.f; runNormalRotation(false, 1.0f); }
        lastGroundedX = x; lastGroundedY = y;
        hasEverHitRing = true;
        if (isBall || isSpider) { yVelocity = yVelocity * 0.699999988079071; jumpBuffered = false; }
        else if (isSwing)       { yVelocity = yVelocity * 0.6000000238418579; jumpBuffered = false; }
        if (type == ObjType::GravityRing) layerFlip(!isUpsideDown); // blue: flip after
        if (type == ObjType::RedJumpRing) boostActive = true;
        break;
    }
    }
    // LABEL_183: ring effects (visual); playTriggerEffect; activatedByPlayer; incrementJumps.
    ring->activatedMask |= (1u << playerIndex);
    incrementJumps();
}

// GJBaseGameLayer::playerTouchedRing  0x140217E40
void World::playerTouchedRing(SimPlayer& p, SimObject& o) {
    if (std::find(p.touchingRings.begin(), p.touchingRings.end(), &o) == p.touchingRings.end())
        p.touchingRings.push_back(&o);
    p.touchedRingIds.insert(o.uniqueId);
    o.lastTouchedStep = stepCounter;
    // Ground modes use an orb as soon as they touch it with a buffered click; flying modes
    // only on the click itself (pushButton).
    if (!p.isShip && !p.isBird && !p.isDart && !p.isSwing && !o.exclusiveRing1856)
        p.ringJump(&o, false);
}

// GJBaseGameLayer::bumpPlayer  0x1402179D0 (pads)
void World::bumpPlayer(SimPlayer& p, SimObject& o) {
    if (!canBeActivatedByPlayer(p, o)) return;
    p.lastPortalX = o.x; p.lastPortalY = o.y + -10.0f;
    o.activatedMask |= (1u << p.playerIndex);
    p.lastActivatedPortal = o.uniqueId;
    if (o.reverses1796) p.reversePlayer(&o);
    // Strengths from the v0.2.2 log ([pad] bumpPlayer): yellow 1, pink 0.65, red 1.25.
    // The spider pad doesn't use it (bumpPad returns before propellPlayer).
    float bumpMod = 1.0f;
    if (o.type == ObjType::PinkJumpPad) bumpMod = 0.65f;
    else if (o.type == ObjType::RedJumpPad) bumpMod = 1.25f;
    p.bumpPad(bumpMod, o.type, o.noEffects, &o);
    p.event(9);
}

// ---- waiting for pseudocode -------------------------------------------------
// PlayerObject::bumpPlayer  0x14039F6A0 (pads)
void SimPlayer::bumpPad(float bumpMod, ObjType type, bool noEffects, SimObject* /*pad*/) {
    if (isPlatformer || !flag2992) releasedSinceJump = true;
    if (type == ObjType::SpiderPad) {
        const bool faces = false;   // isFacingLeft / isFacingDown(pad)  TODO
        if (faces != isUpsideDown) flipGravity(!isUpsideDown, true);
        spiderTestJump(false);      // spiderTestJumpInternal(false) 0x1403943F0
        event(18);
        return;
    }
    propellPlayer(bumpMod, noEffects, type);
    boostActive = false;
    if (type == ObjType::RedJumpPad) {
        boostActive = true;
        lastGroundedX = 0.f; lastGroundedY = 0.f;
    }
}
// PlayerObject::propellPlayer  0x14039F850: pads launch at bumpMod * 16.
void SimPlayer::propellPlayer(float yVel, bool /*noEffects*/, ObjType /*type*/) {
    isRising = true;
    isOnGround2 = false;
    isOnGround = false;
    isOnSlope = false; wasOnSlope = false;
    const float mul = (vehicleSize != 1.0f) ? 0.8f : 1.0f;
    const int s = isUpsideDown ? -1 : 1;
    setYVelocity((float)((float)((float)s * (float)(yVel * 16.0f)) * mul), 0);
    if (isBall || isSpider || isSwing) yVelocity = yVelocity * 0.6000000238418579;
    if (!isBall && !isLocked && !isDashing) { isRotating = false; flag1640 = false; rotateSpeed = 0.f; runNormalRotation(false, 1.0f); }
    lastGroundedX = x; lastGroundedY = y;
}

// PlayerObject::boostPlayer  0x14039FEE0
void SimPlayer::boostPlayer(float yVel) {
    isRising = true;
    isOnGround2 = false;
    isOnGround = false;
    boostActive = true;
    double v = yVel;
    const double whole = (double)(int)yVel;
    if (yVel != whole) v = std::round((v - whole) * 1000.0) / 1000.0 + whole;
    yVelocity = v;
    lastGroundedX = x; lastGroundedY = y;
}
// PlayerObject::reversePlayer  0x140398430
void SimPlayer::reversePlayer(SimObject* o) {
    if (isPlatformer) return;
    if (o && reverseSync) {
        const float v = (float)pendingX;
        const float px = x + v, py = y + v;
        const float dx = o->x - px, dy = o->y - py;
        const float c = isSideways ? dy : dx;
        pendingX = (double)(float)(c + c) + pendingX;
    }
    doReversePlayer(!isGoingLeft);
}
// PlayerObject::doReversePlayer 0x140398510: the rest is art (trail, glow, ball spin).
void SimPlayer::doReversePlayer(bool reverse) {
    const bool was = isGoingLeft;
    isGoingLeft = reverse;                                         // +2498
    if (was != reverse) reverseRelated = 2;                        // +2504 (wave: fade-out streak, visual)
}

static float wrap180(float a) {
    if (a > 180.0f) return a + -360.0f;
    if (a < -180.0f) return a + 360.0f;
    return a;
}

// PlayerObject::startDashing  0x140395910 (visual parts skipped)
void SimPlayer::startDashing(SimObject* ring) {
    if (isDashing) return;
    isDashing = true;
    lastLandTime = 0.0;
    isRotating = false; rotateSpeed = 0.f;
    if (ring) {
        dashRingId = ring->uniqueId;
        dashStartTime = totalTime;
        float a = ring->rotation;                                 // v7
        if (ring->flipX) a = a + 180.0f;
        if (std::fabs(ring->rotationX - ring->rotationY) > 179.0f) a = a + 180.0f;
        float ang = wrap180(std::fmod(-a, 360.0f));               // v10
        if (!isPlatformer) {
            float off = 0.0f;                                     // v11
            if (isSideways) off = -90.0f;
            if (isGoingLeft) off = off + 180.0f;
            if (off != 0.0f) ang = wrap180(ang + off);
            if (std::fabs(ang) > 90.0f) ang = wrap180((ang <= 0.0f ? -180.0f : 180.0f) - ang);
            if (ang > 70.0f || ang < -70.0f) {
                if (ang <= 0.0f) ang = (ang < 70.0f && ang > -180.0f) ? -70.0f : 70.0f;
                else ang = (ang <= 70.0f || ang >= 180.0f) ? -70.0f : 70.0f;
            }
            if (off != 0.0f) ang = wrap180(ang - off);
        }
        // ccpForAngle(angle) * k: the float arguments are lost in the pseudocode.
        // Assumed: degrees -> radians with cocos' 0.01745329252f, and k = 1.
        const float rad = ang * 0.01745329252f;
        float cx = std::cos(rad), cy = std::sin(rad);
        float vx = cx, vy = cy;                                   // v17, v16
        if (isSideways) { vx = cy; vy = cx; }
        dashX = vx;
        dashY = vy;
        if (isPlatformer) {
            if (vx < 0.0f) doReversePlayer(true);
            else if (vx > 0.0f) doReversePlayer(false);
        } else {
            const double t = (float)(vy / std::fabs(vx));
            dashY = t;
            dashX = std::fabs(t);
        }
        dashAngle = ang;
        dashRingDuration = 0.f;                                   // ring +1872, TODO from the level data
    }
    lastGroundedX = 0.f; lastGroundedY = 0.f;
    event(23);
}
// PlayerObject::resetTouchedRings  0x1403982E0: keep only orbs touched again since the last reset.
void SimPlayer::resetTouchedRings(bool removeAll) {
    if (removeAll) { touchingRings.clear(); touchedRingIds.clear(); return; }
    std::vector<SimObject*> keep;
    for (SimObject* r : touchingRings) if (r && touchedRingIds.count(r->uniqueId)) keep.push_back(r);
    touchingRings.swap(keep);
    touchedRingIds.clear();
}

} // namespace pf
