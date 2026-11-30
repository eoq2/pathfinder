// Rings.cpp - orbs and pads (GD 2.2081 Windows).
//   PlayerObject::ringJump            0x140398C00  (docs/re/pseudo/PlayerObject_ringJump.txt)
//   GJBaseGameLayer::playerTouchedRing 0x140217E40
//   GJBaseGameLayer::bumpPlayer        0x1402179D0  (pads; the velocity part is PlayerObject::bumpPlayer, TODO)
#include "World.hpp"
#include <algorithm>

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
        if (!isBall && !isLocked && !isDashing) { isRotating = false; rotateSpeed = 0.f; }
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
    p.bumpPad(1.0f /*TODO lost float arg*/, o.type, o.noEffects, &o);
    p.event(9);
}

// ---- waiting for pseudocode -------------------------------------------------
void SimPlayer::bumpPad(float, ObjType, bool, SimObject*) {}     // PlayerObject::bumpPlayer 0x14039F6A0
void SimPlayer::reversePlayer(SimObject*) {}                      // 0x140398430
void SimPlayer::startDashing(SimObject*) {}                       // 0x140395910
void SimPlayer::resetTouchedRings(bool) { touchingRings.clear(); } // 0x1403982E0 (placeholder)

} // namespace pf
