// Dual.cpp - dual/solo portals, teleports and touch-triggered triggers (batch 12).
//   GJBaseGameLayer::toggleDualMode        0x1402168D0
//   GJBaseGameLayer::teleportPlayer        0x14020FDB0
//   GJBaseGameLayer::playerTouchedTrigger  0x140217F50
// Pseudocode: docs/re/pseudo/batch12.txt.  Helpers we haven't seen yet are marked TODO
// with their address; the visual parts (icons, particles, streaks, colours) are left out.
#include "World.hpp"
#include <cmath>

namespace pf {

// sub_1403A04A0 (TODO, batch 13): the player taking over the other one's state. Placeholder:
// copy the physics state and keep who we are.
void SimPlayer::copyAttributes(const SimPlayer& from) {
    World* w = world; const int idx = playerIndex, uid = uniqueId;
    auto r = rng; auto rc = rngCtx; auto ge = gameEvent; auto ec = eventCtx;
    const bool f2728 = flag2728;
    *this = from;
    world = w; playerIndex = idx; uniqueId = uid;
    rng = r; rngCtx = rc; gameEvent = ge; eventCtx = ec;
    flag2728 = f2728;
}

// ---- GJBaseGameLayer::toggleDualMode  0x1402168D0 ---------------------------------
// (layer, portal, dual, touching player, a5)
void World::toggleDualMode(SimObject* portal, bool dual, SimPlayer* touching, bool noReset) {
    if (isDual == dual) return;
    isDual = dual;
    // +13632 / sub_1404CD610: ground sprite (visual)
    p1.flag2713 = isDual;
    p2.flag2713 = isDual;

    if (isDual) {
        // vtable +1120 / +488 / sub_140388670: put player 2 into the scene (visual)
        SimPlayer& b = p2;
        b.copyAttributes(p1);                                     // sub_1403A04A0(p2)  TODO
        // flag2144 on: both players fall the same way; off: player 2 is mirrored.
        if (flag2144) { b.flipGravity(p1.isUpsideDown, true);  b.setYVelocity(p1.yVelocity, 0); }
        else          { b.flipGravity(!p1.isUpsideDown, true); b.setYVelocity(-p1.yVelocity, 0); }
        b.isOnGround = false;                                     // +2497
        b.isOnGround2 = false;                                    // +2572
        // sub_14038B440(p2, p1[+1835] == 0)  TODO
        // if (b.isDart) sub_1403A0680(p2)     TODO (wave trail?)
        if (levelSetting340) {                                    // two-player levels: p2 starts released
            // +3000 map[1] = 0 (button 1 held state)  TODO
            if (!b.controlsDisabled) {
                b.jumpBuffered = false; b.stateRingJump = false;  // *(WORD*)(+2437) = 0
                b.releasedSinceJump = true;                     // +2460
                if (b.isDashing) b.stopDashing();                 // sub_140396650
            }
        }
        if (!flag12444 && !noReset) {
            // sub_140397B70(p1), sub_140397B70(p2)  TODO
        }
        if (portal) dualPortal = portal;                          // +1032
        if (portal) playerWillSwitchMode(touching ? *touching : p1, *portal); // sub_140212EF0(layer, a4, portal)
        return;
    }

    // ---- solo ----
    // If player 1 is a wave and player 2 touched the portal: sub_140398660(p1, ...)  TODO (wave trail)
    // If player 2 touched it, player 1 takes over player 2's state:
    if (touching && touching->uniqueId == p2.uniqueId) {
        if (!flag12444) { /* sub_140216E80(layer, p1, p1)  TODO */ }
        p1.copyAttributes(p2);                                    // sub_1403A04A0(p1, p2)  TODO
    } else if (touching && !flag12444) {
        // sub_140216E80(layer, p2, p1)  TODO
    }
    // player 2 leaves the scene (vtable +504, opacity, particles, streak): visual
    dualPortal = nullptr;                                         // +1032 = 0
    if (portal && portal->playerFilter1256 == 1) {                // +1256 == 1 (portal options on)
        noPortalBounds = portal->freeMode;                        // +785 = portal +1764
        noGridSnap = portal->noGridSnap1776;                       // +786 = portal +1776
        // +1765: +720 = clamp(+1768, 1, 40), +716 = clamp(+1772, 0, 1): camera (visual)
    }
    int mode = 6;
    if (p1.isShip || p1.isBird || p1.isDart || p1.isSwing) mode = 5;
    else if (p1.isBall) mode = 16;
    else if (p1.isSpider) mode = 33;
    updateDualGround(touching ? *touching : p1, mode, false);     // sub_140213180(layer, a4, mode)
    // wave: sub_14038B5E0 / sub_1403A0680 (trail)  TODO
}

// ---- GJBaseGameLayer::teleportPlayer  0x14020FDB0 ---------------------------------
void World::teleportPlayer(SimObject& o, SimPlayer& p) {
    p.wasTeleported = true;                                          // player +1376
    const int id = o.objectId;
    SimObject* target = findObject(o.targetUid);                  // +1864
    if (target) o.tpYOffset = target->y - o.y;                    // vtable +1648 positions (assumed = x/y)
    const float oldX = p.x, oldY = p.y;

    if (!target && o.tpRandomGroup > 0) {
        // sub_140224280: objects in group +1480; one is picked with its own LCG:
        //   n == 1 ? 0 : (state = state*214013 + 2531011, ((state >> 16) & 0x7FFF) / 32767.0f)
        // Groups aren't loaded yet.  TODO
    }

    if (target) {
        p.lastPortalX = o.x; p.lastPortalY = o.y;                 // +2560 = portal position
        p.lastActivatedPortal = o.uniqueId;                       // +2688
        p.fallStartY = 0.f;                                        // +3132
        float nx, ny;
        if (id == 747) { nx = p.x; ny = o.tpYOffset + o.y; }      // linked pair: keep x, jump by the offset
        else           { nx = target->x; ny = target->y; }        // vtable +1192 real position
        if (o.tpKeepOffset) { nx = nx - (o.x - p.x); ny = ny - (o.y - p.y); }
        if (o.tpIgnoreX) nx = p.x;
        if (o.tpIgnoreY) ny = p.y;
        p.x = nx; p.y = ny;                                       // setPosition (vtable +184)
    }

    switch (o.tpGravity) {                                        // +1908
    case 1: p.flipGravity(false, true); break;
    case 2: p.flipGravity(true, true); break;
    case 3: p.flipGravity(!p.isUpsideDown, true); break;
    default: break;
    }

    if (id != 3022) {                                             // sub_1401993B0 + vtable +1368
        o.activatedMask |= (1u << p.playerIndex);
        o.activatedByPlayer = true;
    }
    if (target) {
        p.lastPortalX = target->x; p.lastPortalY = target->y;     // +2560 = exit position
        p.lastActivatedPortal = target->uniqueId;                 // +2688
        target->activatedMask |= (1u << p.playerIndex);           // sub_1401993B0(target)
        // sub_14038B5E0(p)  TODO;  wave: sub_1403A0680(p)  TODO
        // (no-effects off: the teleport flash, visual)
    }
    // +1880: layer +1280 = 0.5f  TODO (what it is)
    if (target) {
        p.isOnGround2 = false;                                    // +2572
        p.lastGroundedX = 0.f; p.lastGroundedY = 0.f;             // +2604 = unk_1406C2450 (assumed zero)
        // sub_1403A0680(p)  TODO
    }
    if (o.tpFlag1888) {
        // sub_14039FC60(p, ..., +1900)  TODO
    } else if (o.tpOverrideVel) {
        if (o.tpVelocity != 0.f || o.tpAddVel) {
            // ccpForAngle(angle) * length: the angle argument is hidden in the pseudocode.  TODO (asm)
            // then: sideways swaps x/y; +2386 = 1; yVel = v.y (+ yVel when adding);
            // platformer: xVel(+2808) = v.x (+ xVel), +2964 = 1.
        } else {
            p.boostActive = false;                                // +2386
            p.yVelocity = 0.0;                                    // +2464
            if (p.isPlatformer) { p.platformerXVelocity = 0.0; p.affectedByForces = false; }
        }
    }
    // +1913: layer +1888 = {1,1}  TODO (what it is)
    if (o.tpSnapGround) { p.lastGroundedX = p.x; p.lastGroundedY = p.y; }
    if (p.isDashing && o.tpRedirectDash) {
        // turns the dash by sub_14022E8B0's angle, sets the dash angle (+1408) and the
        // direction (doReversePlayer 0x140398510), then sub_1403961C0.  TODO
    }
    // if (target) sub_140239BA0(layer, p)  TODO
    (void)oldX; (void)oldY;
    p.event(25);
}

// ---- GJBaseGameLayer::playerTouchedTrigger  0x140217F50 ---------------------------
// Touch-triggered triggers (and speed portals, which are triggers that fire on touch).
void World::playerTouchedTrigger(SimPlayer& p, SimObject& o) {
    if (o.objectId == 3640) o.lastTouchedStep = stepCounter;      // vtable +1656(+992)
    if (!o.touchTriggered) return;                                // +1488
    const std::pair<int,int> key{ o.uniqueId, o.touchMulti1756 ? 0 : p.uniqueId };
    const bool touching = activationContact.count(key) != 0;      // still in contact from before
    if (o.touchHold1680) {
        if (!touching) triggerActivated.erase(key);               // sub_1402620E0: re-arm
        activationContact[key] = stepCounter;
    }
    if (!triggerActivated.count(key)) {
        triggerActivated[key] = true;                             // sub_140261FF0
        // objectId 1268 (spawn trigger): sub_1404B90F0 gathers something first  TODO
        triggerObject(o, p.uniqueId);                             // vtable +1128
    }
    // vtable +1320 (visual)
}

// EffectGameObject::triggerObject 0x1404A5F30 - batch 13.  Speed portals live here.
void World::triggerObject(SimObject&, int) {}

} // namespace pf
