// ObjPhysics.cpp - port of GJBaseGameLayer::collisionCheckObjects (GD 2.2081 Windows, 0x140214960).
// Pseudocode: docs/re/pseudo/GJBaseGameLayer_collisionCheckObjects.txt.
//
// For every object in the sections around the player:
//   solids (0, 21) and hazards (2, 47) are only collected; checkCollisions handles them after.
//   Everything else that overlaps the player is handled right here (portals, pads, orbs, ...).
// Functions marked TODO are named after the GD function they wait for.
#include "World.hpp"
#include <cmath>

namespace pf {

void World::collisionCheckObjects(SimPlayer& p, std::vector<SimObject*>& objects) {
    Rect pr = p.rect();

    for (SimObject* o : objects) {
        if (o->isAnticheatSpike) continue;   // the game never treats it as an object to collide with
        if (o->type == ObjType::Decoration || o->disabled || o->removed) continue;

        switch (o->type) {
        case ObjType::Solid:
        case ObjType::Breakable:
            solids.push_back(o);
            continue;
        case ObjType::Hazard:
        case ObjType::AnimatedHazard:
            hazards.push_back(o);
            continue;
        case ObjType::CollisionObject:
            continue;
        default:
            break;
        }

        if (o->activatedMask & (1u << p.playerIndex)) continue;  // vtable +1376 hasBeenActivatedByPlayer

        // Overlap test: rectangle, or circle when the object has a radius.
        const Rect r = o->rect();                    // slopes use vtable +1160 here  TODO
        if (o->radius <= 0.f) {
            if (r.minX() > pr.maxX() || pr.minX() > r.maxX() || r.minY() > pr.maxY() || pr.minY() > r.maxY())
                continue;
        } else if (!playerCircleCollision(p, *o)) {
            continue;
        }
        // Rotated objects: both boxes must overlap each other (lines 245-251).
        if (o->hasOrientedBox && (!circleDistanceMode463 || o->radius <= 0.f)) {
            const OBB2D ob = o->orientedBox(), pb = p.orientedBox();
            if (!(ob.overlaps1Way(pb) && pb.overlaps1Way(ob))) continue;
        }
        // Player filter (+828 vs object +1256/+1792).
        if (!(activePlayerFilter == 0 || o->playerFilter1256 != 1 || o->playerFilterId == 0 ||
              o->playerFilterId == activePlayerFilter))
            continue;

        auto markPortal = [&] { p.lastPortalX = o->x; p.lastPortalY = o->y; p.lastActivatedPortal = o->uniqueId; };
        auto finishPortal = [&] { o->activatedMask |= (1u << p.playerIndex); o->activatedByPlayer = true; }; // vtable +1368

        switch (o->type) {
        case ObjType::InverseGravityPortal:
        case ObjType::NormalGravityPortal:
        case ObjType::GravityTogglePortal: {
            if (!canBeActivatedByPlayer(p, *o)) break;
            bool flip = o->type == ObjType::InverseGravityPortal ? true
                      : o->type == ObjType::NormalGravityPortal ? false
                      : !p.isUpsideDown;
            markPortal();
            flipGravity(p, flip, o->noEffects || o->flag1302);      // GJBaseGameLayer::flipGravity 0x140212B00
            finishPortal();
            p.event(o->type == ObjType::InverseGravityPortal ? 50 : o->type == ObjType::NormalGravityPortal ? 51 : 52);
            break;
        }
        case ObjType::ShipPortal: case ObjType::UfoPortal: case ObjType::BallPortal:
        case ObjType::WavePortal: case ObjType::RobotPortal: case ObjType::SpiderPortal:
        case ObjType::SwingPortal: case ObjType::CubePortal: {
            if ((o->type == ObjType::WavePortal || o->type == ObjType::SwingPortal) && isPlatformerLevel) break;
            if (!canBeActivatedByPlayer(p, *o)) break;
            playerWillSwitchMode(p, *o);
            markPortal();
            switchToMode(p, *o);                                     // toggleXMode(true, ...) + bounds  TODO
            finishPortal();
            break;
        }
        case ObjType::YellowJumpPad: case ObjType::PinkJumpPad:
        case ObjType::RedJumpPad: case ObjType::SpiderPad:
            bumpPlayer(p, *o);                                       // Rings.cpp
            break;
        case ObjType::GravityPad: {
            // Lines 363-389.  Facing: sub_1401A19D0 isFacingLeft (sideways) / sub_1401A1910 isFacingDown.
            const bool facing = p.isSideways ? objectFacesLeft(*o) : objectFacesDown(*o);
            const bool flip = !facing;
            if (p.isUpsideDown == flip || !canBeActivatedByPlayer(p, *o)) break;
            if (o->reverses1796) p.reversePlayer(o);
            // v14[1052]==0 -> vtable +1280 (pad effect, visual)
            p.lastPortalX = o->x; p.lastPortalY = o->y + -10.0f;     // +2560
            finishPortal();                                          // vtable +1368
            p.lastActivatedPortal = o->uniqueId;                     // +2688
            p.propellPlayer(0.8f, o->noEffects, o->type);            // 0x14039F850 (0.8 from the v0.2.2 log)
            flipGravity(p, flip, true);                              // 0x140212B00
            p.padRingRelated = true;                                     // +2016
            p.event(48);
            break;
        }
        case ObjType::YellowJumpRing: case ObjType::PinkJumpRing: case ObjType::GravityRing:
        case ObjType::GreenRing: case ObjType::DropRing: case ObjType::RedJumpRing:
        case ObjType::CustomRing: case ObjType::DashRing: case ObjType::GravityDashRing:
        case ObjType::SpiderOrb: case ObjType::TeleportOrb:
            playerTouchedRing(p, *o);                                // Rings.cpp
            break;
        case ObjType::InverseMirrorPortal: case ObjType::NormalMirrorPortal:
            // mirror is visual only for physics; skipped (toggleFlipped 0x1402467D0).
            if (canBeActivatedByPlayer(p, *o)) { markPortal(); finishPortal(); }
            break;
        case ObjType::RegularSizePortal: case ObjType::MiniSizePortal:
            if (!canBeActivatedByPlayer(p, *o)) break;
            markPortal();
            togglePlayerScale(p, o->type == ObjType::MiniSizePortal, o->noEffects); // 0x1403A0700
            finishPortal();
            break;
        case ObjType::Modifier: case ObjType::EnterEffectObject:
            playerTouchedTrigger(p, *o);                             // touch triggers (speed portals) 0x140217F50
            break;
        case ObjType::DualPortal:                                    // case 0x17
            if (!canBeActivatedByPlayer(p, *o)) break;
            markPortal();
            p2.flag2728 = true;
            toggleDualMode(o, true, &p);                             // 0x1402168D0
            p2.flag2728 = false;
            finishPortal();                                          // (playShineEffect is visual) + vtable +1320
            break;
        case ObjType::SoloPortal:                                    // case 0x18
            if (!canBeActivatedByPlayer(p, *o)) break;
            markPortal();
            toggleDualMode(o, false, &p);
            finishPortal();
            p.event(58);
            break;
        case ObjType::Slope:
            collidedWithSlope(p, *o);                                // 0x14038F810 TODO
            break;
        case ObjType::TeleportPortal:
            if (!canBeActivatedByPlayer(p, *o)) break;
            p.event(59);
            teleportPlayer(*o, p);                                   // 0x14020FDB0
            pr = p.rect();                                           // LABEL_223: the player moved
            break;
        case ObjType::Special:
            // Lines 783-852: special blocks set a per-step state counter to 2
            // (update() counts it down, so it lasts while touching + one step).
            switch (o->objectId) {
            case 1859: p.stateHitHead = 2; break;
            case 2866: p.stateFlipGravity = 2; break;
            case 1755: p.stateDartSlide = 2; break;
            case 1813: p.stateNoAutoJump = 2; break;
            case 1829: if (p.isDashing) { p.stopDashing(); p.jumpBuffered = false; } break;
            case 2069: case 3645: {                                  // force blocks
                p.stateForce = 2;
                if (o->forceBlockId > 0) {
                    if (p.forceBlocksUsed.count(o->forceBlockId)) break;
                    p.forceBlocksUsed.insert(o->forceBlockId);
                }
                float fx = 0.f, fy = 0.f;
                calculateForceToTarget(*o, p, fx, fy);               // 0x1404C1EC0 TODO
                p.forceX = p.forceX + fx;
                p.forceY = p.forceY + fy;
                const float len2 = (float)(p.forceX * p.forceX) + (float)(p.forceY * p.forceY);
                const float len = std::sqrt(len2);
                if (len > 9999.0f) { /* CCPoint::operator* scale back: factor unknown  TODO */ }
                break;
            }
            default: break;
            }
            break;
        case ObjType::SecretCoin: case ObjType::Collectible: case ObjType::UserCoin:
            // pickups: no physics, but collectibles can change item counters (pickupItem). TODO
            break;
        default:
            break;
        }
    }
}

// ============================================================================
// GJBaseGameLayer::canBeActivatedByPlayer  0x1402178C0
// Objects that can fire more than once (vtable +1576) only fire on a new contact: the map
// (object, player) -> step remembers the contact. Otherwise: once per player.
// ============================================================================
// GameObject::isFacingDown 0x1401A1910 / isFacingLeft 0x1401A19D0 (from the asm).
// r = (int)getObjectRotation() (truncated); f = isFlipY().
static bool tiltedDown(int r) {
    return (unsigned)(r - 91) <= 178u || (unsigned)(r + 269) <= 178u;    // r in [91, 269] or [-269, -91]
}
bool objectFacesDown(const SimObject& o) {
    const int r = (int)o.rotation;
    const bool f = o.flipY;
    if (r != 90 * (r / 90)) { const bool d = tiltedDown(r); return f ? !d : d; }
    const int a = r < 0 ? -r : r;
    return f ? (a != 180) : (a == 180);
}
bool objectFacesLeft(const SimObject& o) {
    const int r = (int)o.rotation;
    const bool f = o.flipY;
    if (r != 90 * (r / 90)) { const bool d = tiltedDown(r); return f ? !d : d; }
    const int a = r < 0 ? r + 360 : r;
    return (a == 270 && !f) || (a == 90 && f);
}

bool World::canBeActivatedByPlayer(SimPlayer& p, SimObject& o) {
    const std::pair<int,int> key{o.uniqueId, p.uniqueId};
    if (o.multiActivate) {
        auto it = activationContact.find(key);
        if (it != activationContact.end()) { it->second = stepCounter; return false; }
    }
    activationContact[key] = stepCounter;
    return !(o.activatedMask & (1u << p.playerIndex));
}

// GJBaseGameLayer::flipGravity  0x140212B00: in dual mode with both players in the same
// mode, the other player gets the opposite gravity.
void World::flipGravity(SimPlayer& p, bool flip, bool noEffects) {
    if (p.isUpsideDown == flip) return;
    p.flipGravity(flip, noEffects);
    if (!flag2144 && isDual && !levelSetting340) {
        SimPlayer& a = p1; SimPlayer& b = p2;
        if (a.isShip == b.isShip && a.isBall == b.isBall && a.isBird == b.isBird &&
            a.isSpider == b.isSpider && a.isRobot == b.isRobot && a.isSwing == b.isSwing) {
            SimPlayer& other = (p.uniqueId == p1.uniqueId) ? p2 : p1;
            other.flipGravity(!flip, noEffects);
        }
    }
}

// GJBaseGameLayer::playerWillSwitchMode  0x140212EF0
void World::playerWillSwitchMode(SimPlayer& p, SimObject& o) {
    currentModePortal = &o;
    if (o.playerFilter1256 == 1) {
        noPortalBounds = o.freeMode;                 // portal +1764 ("free mode")
        // +786 / +720 / +716: camera settings from the portal (visual)
    }
    updateDualGround(p, (int)o.type, false);         // sets the corridor bounds
    p.event(0 /* objectTypeToGameEvent(type) 0x140232560  TODO */);
    if (isDual && !levelSetting340) {
        SimPlayer& other = (p.uniqueId == p1.uniqueId) ? p2 : p1;
        bool same = false;
        switch (o.type) {
        case ObjType::ShipPortal:   same = other.isShip; break;
        case ObjType::CubePortal:   same = !other.isShip && !other.isBird && !other.isDart && !other.isSwing &&
                                           !other.isBall && !other.isRobot && !other.isSpider; break;
        case ObjType::BallPortal:   same = other.isBall; break;
        case ObjType::UfoPortal:    same = other.isBird; break;
        case ObjType::RobotPortal:  same = other.isRobot; break;
        case ObjType::SpiderPortal: same = other.isSpider; break;
        case ObjType::SwingPortal:  same = other.isSwing; break;
        default: break;
        }
        if (!flag2144 && same) p.flipGravity(!other.isUpsideDown, true);
    }
}

// The per-type portal code of collisionCheckObjects (lines 307-356, 429-462, 490-521, 583-648, 749-782, 853-887).
void World::switchToMode(SimPlayer& p, SimObject& o) {
    const bool ne = o.noEffects;
    switch (o.type) {
    case ObjType::ShipPortal:
        p.switchedToMode(5);
        p.toggleFlyMode(true, ne);
        break;
    case ObjType::UfoPortal:    p.switchedToMode(19); p.toggleBirdMode(true, ne);  break;
    case ObjType::WavePortal:   p.switchedToMode(26); p.toggleDartMode(true, ne);  break;
    case ObjType::SwingPortal:  p.switchedToMode(41); p.toggleSwingMode(true, ne); break;
    case ObjType::BallPortal:
        p.toggleFlyMode(false, false); p.toggleBirdMode(false, false); p.toggleDartMode(false, false);
        p.toggleRobotMode(false, false); p.toggleSpiderMode(false, false); p.toggleSwingMode(false, false);
        p.toggleRollMode(true, ne);
        break;
    case ObjType::RobotPortal:
        p.toggleFlyMode(false, false); p.toggleBirdMode(false, false); p.toggleRollMode(false, false);
        p.toggleDartMode(false, false); p.toggleSpiderMode(false, false); p.toggleSwingMode(false, false);
        p.toggleRobotMode(true, ne);
        break;
    case ObjType::SpiderPortal:
        p.toggleFlyMode(false, false); p.toggleBirdMode(false, false); p.toggleRollMode(false, false);
        p.toggleDartMode(false, false); p.toggleRobotMode(false, false); p.toggleSwingMode(false, false);
        p.toggleSpiderMode(true, ne);
        break;
    case ObjType::CubePortal:
        p.toggleFlyMode(false, false); p.toggleBirdMode(false, false); p.toggleRollMode(false, false);
        p.toggleDartMode(false, false); p.toggleRobotMode(false, false); p.toggleSpiderMode(false, false);
        p.toggleSwingMode(false, false);
        break;
    default: break;
    }
    // vtable +1120 (true) after ship/ufo/wave/swing: TODO identify (camera/ground?)
}

void World::destroyObject(SimObject& o) { o.removed = true; }

// ============================================================================
// The corridor: updateDualGround 0x140213180, getGroundHeightForMode 0x140211D50,
// animateInDualGroundNew 0x140213370, getMinPortalY 0x140213690, getMaxPortalY 0x140213770.
// ============================================================================
float World::getGroundHeightForMode(int type) {
    for (int guard = 0; guard < 2; ++guard) {
        switch (type) {
        case 5: case 19: case 26: case 41: return 300.0f;
        case 16: return 240.0f;
        case 23: case 24:
            if (currentGroundMode == 23 || currentGroundMode == 24) return 270.0f;
            type = currentGroundMode;
            continue;
        default: return 270.0f;
        }
    }
    return 270.0f;
}

void World::updateDualGround(SimPlayer& p, int mode, bool instant) {
    if (!(mode == 23 || mode == 24)) currentGroundMode = mode;
    float h = getGroundHeightForMode(mode);
    if (isDual) {
        SimPlayer& other = (p.uniqueId == p1.uniqueId) ? p2 : p1;
        const int m2 = (other.isShip || other.isBird || other.isDart || other.isSwing) ? 5 : (other.isBall ? 16 : 6);
        h = std::fmax(getGroundHeightForMode(m2), h);     // second operand lost in the pseudocode; assumed h
    }
    if (!noPortalBounds && (h != 270.0f || mode == 33 || isDual)) {
        animateInDualGroundNew(currentModePortal, h, instant);   // args lost; portal and height assumed
        return;
    }
    corridorActive = false;
    // camera tween: visual
}

void World::animateInDualGroundNew(SimObject* portal, float height, bool /*instant*/) {
    SimObject* src = portal;
    if (isDual) src = dualPortal ? dualPortal : (defaultPortal ? defaultPortal : portal);
    if (!src) src = defaultPortal;
    const float py = src ? src->y : 0.0f;                      // vtable +1648 position  TODO confirm
    float bottom = py - (float)(height * 0.5f);
    if (!noGridSnap) bottom = std::floor(bottom / 30.0f) * 30.0f;
    groundCenterY = std::fmax(90.0f, bottom) + (float)(height * 0.5f);
    groundHeight = height;
    groundPortalY = py;
    corridorActive = true;
}

float World::getMinPortalY() {
    if (flag572 == 0.0f || flag672)
        return std::fmax(90.0f, (float)(groundCenterY - (float)((float)(groundHeight * 0.5f) / cameraZoom)) + cameraOffsetY436);
    return 90.0f;                                             // ground-object branch  TODO
}

float World::getMaxPortalY() {
    if (flag572 != 0.0f && !flag672) return 390.0f;           // ground-object branch  TODO
    return getMinPortalY() + (float)(groundHeight / cameraZoom);
}

// GJBaseGameLayer::playerCircleCollision  0x140211DF0
bool World::playerCircleCollision(SimPlayer& p, SimObject& o) {
    float r = (o.scaleX == 1.0f && o.scaleY == 1.0f) ? o.radius : std::fmax(o.scaleX, o.scaleY) * o.radius;
    const Rect pr = p.rect();
    if (circleDistanceMode463) {
        const float dx = p.x - o.x, dy = p.y - o.y;
        return (float)((float)(pr.w * 0.5f) + r) >= std::sqrt(dx * dx + dy * dy);
    }
    if (o.x >= pr.minX() && o.x <= pr.maxX() && o.y >= pr.minY() && o.y <= pr.maxY()) return true;
    auto isOutside = [&](float cx, float cy) {
        const float dx = cx - o.x, dy = cy - o.y;
        return r <= std::fabs(std::sqrt(dx * dx + dy * dy));
    };
    if (isOutside(pr.maxX(), pr.maxY()) && isOutside(pr.maxX(), pr.minY()) && isOutside(pr.minX(), pr.minY()) && isOutside(pr.minX(), pr.maxY()))
        return false;
    return true;
}

// ---- stubs, named after the GD function each waits for ---------------------
void World::togglePlayerScale(SimPlayer& p, bool mini, bool ne) { p.togglePlayerScale(mini, ne); } // 0x1403A0700
void World::calculateForceToTarget(SimObject&, SimPlayer&, float& fx, float& fy) { fx = fy = 0.f; } // 0x1404C1EC0

} // namespace pf

namespace pf {

// ---- OBB2D -----------------------------------------------------------------------------
// OBB2D::calculateWithCenter 0x14006DA80 (+ computeAxes, inlined). The two scale factors
// are hidden in the pseudocode: half the width/height for the edges, and 1 / |axis|^2 for the
// axes (assumed computed in float; to confirm with the asm).
void OBB2D::calculateWithCenter(float centerX, float centerY, float width, float height, float angle) {
    const float s = std::sin(angle), c = std::cos(angle);
    const float hw = width * 0.5f, hh = height * 0.5f;
    const float Xx = c * hw, Xy = s * hw;               // v16 = (cos, sin) * w/2
    const float Yx = -s * hh, Yy = c * hh;              // v13 = (-sin, cos) * h/2
    cx[0] = (float)(centerX - Xx) - Yx; cy[0] = (float)(centerY - Xy) - Yy;   // +320
    cx[1] = (float)(centerX + Xx) - Yx; cy[1] = (float)(centerY + Xy) - Yy;   // +328
    cx[2] = (float)(centerX + Xx) + Yx; cy[2] = (float)(centerY + Xy) + Yy;   // +336
    cx[3] = (float)(centerX - Xx) + Yx; cy[3] = (float)(centerY - Xy) + Yy;   // +344
    for (int a = 0; a < 2; ++a) {
        const int k = a == 0 ? 1 : 3;                     // axis 0 = c1 - c0, axis 1 = c3 - c0
        float x = cx[k] - cx[0], y = cy[k] - cy[0];
        const float inv = 1.0f / (float)((float)(x * x) + (float)(y * y));
        x = x * inv; y = y * inv;
        ax[a] = x; ay[a] = y;
        origin[a] = (double)((float)(cy[0] * y) + (float)(cx[0] * x));   // +416 / +424
    }
    // (orderCorners 0x14006DDA0 then sorts a copy of the corners: not used by the overlap test)
}

bool OBB2D::overlaps1Way(const OBB2D& o) const {
    for (int a = 0; a < 2; ++a) {
        const float x = ax[a], y = ay[a];
        double lo = (double)((float)(x * o.cx[0]) + (float)(y * o.cy[0]));
        double hi = lo;
        for (int k = 1; k < 4; ++k) {
            const double t = (double)((float)(y * o.cy[k]) + (float)(x * o.cx[k]));
            if (lo <= t) hi = std::fmax(t, hi);
            else lo = t;
        }
        if (lo > origin[a] + 1.0 || origin[a] > hi) return false;
    }
    return true;
}

Rect SimObject::rect() const {
    if (!hasOrientedBox)
        return objectRect(scaleX, scaleY, width, height, absScale, rotated90, offX, offY, x, y, rectMulW, rectMulH);
    // OBB2D::getBoundingRect 0x14006E270 (min/max start at 0, a 0 min is replaced: kept as in the game)
    const OBB2D b = orientedBox();
    float minX = 0.f, maxX = 0.f, minY = 0.f, maxY = 0.f;
    for (int k = 0; k < 4; ++k) {
        const float px = b.cx[k], py = b.cy[k];
        maxX = px > maxX ? px : maxX;
        if (minX > px || minX == 0.f) minX = px;
        maxY = py > maxY ? py : maxY;
        if (minY > py || minY == 0.f) minY = py;
    }
    return Rect{ minX, minY, maxX - minX, maxY - minY };
}

OBB2D SimObject::orientedBox() const {
    OBB2D b;
    const float w = (float)((float)(rectMulW * width) * scaleX);    // mulss order from the asm
    const float h = (float)((float)(rectMulH * height) * scaleY);
    const float angle = -rotation * 0.017453292f;
    b.calculateWithCenter(x + offX, y + offY, w, h, angle);
    return b;
}

} // namespace pf
