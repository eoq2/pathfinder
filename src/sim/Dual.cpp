// Dual.cpp - dual/solo portals, teleports and touch-triggered triggers (batch 12).
//   GJBaseGameLayer::toggleDualMode        0x1402168D0
//   GJBaseGameLayer::teleportPlayer        0x14020FDB0
//   GJBaseGameLayer::playerTouchedTrigger  0x140217F50
// Pseudocode: docs/re/pseudo/batch12.txt.  Helpers we haven't seen yet are marked TODO
// with their address; the visual parts (icons, particles, streaks, colours) are left out.
#include "World.hpp"
#include <cmath>
#include <cstring>

namespace pf {

// PlayerObject::copyAttributes  sub_1403A04A0 (batch 13): this player takes over `from`.
void SimPlayer::copyAttributes(const SimPlayer& from) {
    flag2017 = true;                                       // +2017: flips don't halve the velocity
    totalTime = from.totalTime;                            // self[340] = +2720
    x = from.x; y = from.y;                                // +2704 and setPosition(from.getPosition())
    prevPosX = from.prevPosX; prevPosY = from.prevPosY;    // self[319] = +2552
    flipGravity(from.isUpsideDown, true);                  // sub_14039A1D0
    doReversePlayer(from.isGoingLeft);                     // sub_140398510
    toggleFlyMode(from.isShip, false);                     // sub_14039A4F0
    toggleBirdMode(from.isBird, false);                    // sub_14039A820
    toggleRollMode(from.isBall, false);                    // sub_14039B570
    toggleDartMode(from.isDart, false);                    // sub_14039AF90
    toggleRobotMode(from.isRobot, false);                  // sub_14039B6F0
    toggleSpiderMode(from.isSpider, false);                // sub_14039BA70
    toggleSwingMode(from.isSwing, false);                  // sub_14039AB20
    updateTimeMod(from.playerSpeed, false);                // sub_1403A0D50 (args hidden: assumed from's speed)
    togglePlayerScale(from.vehicleSize != 1.0f, false);    // sub_1403A0700
    setYVelocity(from.yVelocity, 0);                       // sub_140388D10
    flag2017 = false;
    jumpBuffered = from.jumpBuffered;                      // +2437
    stateRingJump = from.stateRingJump;                    // +2438
}

// PlayerObject::updateTimeMod  0x1403A0D50 (batch 14): every speed has its own jump strength,
// gravity and x speed multiplier (+1984 / +1992 / +1976). 1.3 and 1.6 share theirs.
static double bitsToDouble(unsigned long long b) { double d; std::memcpy(&d, &b, 8); return d; }
void SimPlayer::updateTimeMod(float speed, bool /*noEffects*/) {
    // (the speed-change particle effect at the start is visual)
    playerSpeed = speed;                                           // +2548
    unsigned long long xs = 0x4017147B60000000ULL;                 // 5.7700018882751465
    if (speed == 0.9f) {
        jumpVelocity = bitsToDouble(0x40265C2D20000000ULL);        // 11.180031776428223
        gravity = bitsToDouble(0x3FEEA99100000000ULL);             // 0.9581990242004395
    } else if (speed == 0.7f) {
        jumpVelocity = bitsToDouble(0x40253D74D594F26BULL);        // 10.620032
        gravity = bitsToDouble(0x3FEE161C36976BC2ULL);             // 0.940199
        xs = 0x4017EB85A4F00EF1ULL;                                // 5.980002
    } else if (speed == 1.1f) {
        jumpVelocity = bitsToDouble(0x4026D70E6F2E8C05ULL);        // 11.420032
        gravity = bitsToDouble(0x3FEEA15FCC1871E7ULL);             // 0.957199
        xs = 0x40177AE1CDE5D181ULL;                                // 5.870002
    } else if (speed == 1.3f || speed == 1.6f) {
        jumpVelocity = bitsToDouble(0x402675C6C11A1123ULL);        // 11.230032
        gravity = bitsToDouble(0x3FEEC22467BE553BULL);             // 0.961199
        xs = 0x401800008637BD06ULL;                                // 6.000002
    }
    speedMultiplier = bitsToDouble(xs);                            // +1976
    // updateRobotAnimationSpeed / ball rotation / trail: visual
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
        b.copyAttributes(p1);                                     // sub_1403A04A0
        // flag2144 on: both players fall the same way; off: player 2 is mirrored.
        if (flag2144) { b.flipGravity(p1.isUpsideDown, true);  b.setYVelocity(p1.yVelocity, 0); }
        else          { b.flipGravity(!p1.isUpsideDown, true); b.setYVelocity(-p1.yVelocity, 0); }
        b.isOnGround = false;                                     // +2497
        b.isOnGround2 = false;                                    // +2572
        // sub_14038B440(p2, ...) = show/hide the player (+1835): visual
        // if (b.isDart) sub_1403A0680(p2)     TODO (wave trail?)
        if (levelSetting340) {                                    // two-player levels: p2 starts released
            // +3000 map[1] = 0 (button 1 held state)  TODO
            if (!b.controlsDisabled) {
                b.jumpBuffered = false; b.stateRingJump = false;  // *(WORD*)(+2437) = 0
                b.releasedSinceJump = true;                     // +2460
                if (b.isDashing) b.stopDashing();                 // sub_140396650
            }
        }
        (void)noReset; // !flag12444 && !noReset: sub_140397B70(p1/p2) spawn the portal flash: visual
        if (portal) dualPortal = portal;                          // +1032
        if (portal) playerWillSwitchMode(touching ? *touching : p1, *portal); // sub_140212EF0(layer, a4, portal)
        return;
    }

    // ---- solo ----
    // If player 1 is a wave and player 2 touched the portal: sub_140398660(p1, ...)  TODO (wave trail)
    // If player 2 touched it, player 1 takes over player 2's state:
    if (touching && touching->uniqueId == p2.uniqueId) {
        if (!flag12444) { /* sub_140216E80(layer, p1, p1)  TODO */ }
        p1.copyAttributes(p2);                                    // sub_1403A04A0(p1, p2)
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

    if (id != 3022) {                                             // playShineEffect (visual) + vtable +1368
        o.activatedMask |= (1u << p.playerIndex);
        o.activatedByPlayer = true;
    }
    if (target) {
        p.lastPortalX = target->x; p.lastPortalY = target->y;     // +2560 = exit position
        p.lastActivatedPortal = target->uniqueId;                 // +2688
        // playShineEffect(target): visual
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

// ---- EffectGameObject::triggerObject  0x1404A5F30 (batch 13) -----------------------
// (object, layer, player uid, remap keys). Only the parts that move the player are here;
// everything else (colours, groups, spawn, move, ...) comes with the trigger batches.
void World::triggerObject(SimObject& o, int playerUid) {
    switch (o.objectId) {
    // Speed portals (LABEL_92): the speed waits in layer +1256 and is given to the players
    // at the start of the next step (GJBaseGameLayer::update lines 387-395).
    case 200: case 201: case 202: case 203: case 1334: {
        float speed = 0.9f;                                    // 201 normal   (0x3F666666)
        if (o.objectId == 200) speed = 0.7f;                   // slow         (0x3F333333)
        else if (o.objectId == 202) speed = 1.1f;              // fast         (0x3F8CCCCD)
        else if (o.objectId == 203) speed = 1.3f;              // faster       (0x3FA66666)
        else if (o.objectId == 1334) speed = 1.6f;             // fastest      (0x3FCCCCCD)
        pendingSpeed = speed;                                  // +1256
        pendingSpeedNoEffects = o.noEffects;                   // +1260
        // playShineEffect (sub_1401993B0): visual
        // vtable +1080 addToSpeedObjects(o): the time-for-position table (visual/progress)
        break;
    }
    // Gravity trigger: player gravity multiplier (+2948) = +1752.
    case 2066:
        if (o.trigPlayerTouching1702) {
            if (playerUid == p1.uniqueId) p1.gravityMod = o.gravityValue1752;
            else if (playerUid == p2.uniqueId) p2.gravityMod = o.gravityValue1752;
        } else {
            if (!o.trigPlayer2Only1701) p1.gravityMod = o.gravityValue1752;
            if (!o.trigPlayer1Only1700) p2.gravityMod = o.gravityValue1752;
        }
        break;
    case 3022:                                                 // teleport trigger
        teleportPlayer(o, p1);                                 // sub_14020FDB0(layer, o, null -> player 1)
        break;
    case 1932: activatePlayerControlTrigger(o); break;         // 0x1402174E0
    // 1917 reverse (vtable +1240),
    // 1912 random (own LCG qword_1406C2E90), 3608 spawn particle (calls CRT rand() 3 times!) ...  TODO
    default:
        break;
    }
}

// ---- GJBaseGameLayer::activatePlayerControlTrigger  0x1402174E0 --------------------
// P1 (+1700) / P2 (+1701) options pick the players; neither = both.
static void playerControl(SimPlayer& p, const SimObject& o, bool platformerLevel) {
    if (o.pcStopJump) {
        // +3016 == 0: button-1 held state = 0  (input bookkeeping)
        if (!p.controlsDisabled) {
            p.jumpBuffered = false; p.stateRingJump = false;       // *(WORD*)+2437 = 0
            p.releasedSinceJump = true;                            // +2460
            if (p.isDashing) p.stopDashing();
        }
    }
    if (platformerLevel && o.pcStopMove) {
        p.releaseButton(Button::Left);
        p.releaseButton(Button::Right);
        if (!p.controlsDisabled) {
            p.holdingLeft = false;                                 // +2817
            if (p.platformerXVelocity < 0.0) p.isMoving = false;   // +2904
            p.holdingRight = false;                                // +2816
            if (p.platformerXVelocity > 0.0) p.isMoving = false;
        }
    }
    if (o.pcStopRot) { p.isRotating = false; p.rotateSpeed = 0.f; }  // +1832/+1640/+1824
    if (o.pcStopSlide) { p.boostActive = false; p.affectedByForces = false; }   // +2386 / +2964
}

void World::activatePlayerControlTrigger(SimObject& o) {
    bool doP1 = o.trigPlayer1Only1700, doP2 = o.trigPlayer2Only1701;
    if (!doP1 && !doP2) { doP1 = true; doP2 = true; }
    if (doP1) playerControl(p1, o, isPlatformerLevel);
    if (doP2) playerControl(p2, o, isPlatformerLevel);
}

} // namespace pf
