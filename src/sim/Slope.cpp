// Slope.cpp - slopes (batch 14).
//   PlayerObject::preSlopeCollision         0x14038F2E0
//   PlayerObject::collidedWithSlopeInternal 0x14038F810
//   PlayerObject::postCollision, slope parts (lines 219-363 and 923-966)
//   GJBaseGameLayer::checkCollisions, slope bookkeeping (lines 137-153)
// Pseudocode: docs/re/pseudo/batch14.txt (+ PlayerObject_postCollision.txt).
//
// Still TODO here:
//   sideways gameplay (handleRotatedCollisionInternal 0x14038F140)
//   (updateSlopeRotation 0x140390BC0 = convertToClosestRotation + updateRotation: visual)
#include "World.hpp"
#include <cmath>

namespace pf {

static bool slopeDirBit(int t) { return t <= 6 && t >= 0 && ((106 >> t) & 1); }   // _bittest(106, t): 1,3,5,6

// GameObject::slopeYPos(float x)  0x1401A13B0: height of the slope's surface at x (the
// line through the hitbox diagonal, continued past its ends), in doubles. Hazard slopes
// (+1096) are 4 units smaller.
double SimObject::slopeYPos(float px) const {
    const Rect r = rect();                                         // vtable +1168
    const double minX = r.minX(), maxX = r.maxX(), minY = r.minY();
    const double maxY = (double)r.maxY();
    const double k = (double)(float)(r.h / r.w);
    const double xd = (double)px;
    double y;
    if (minX < xd) {
        const double t = (xd - maxX) * k;
        y = slopeUphill ? t + maxY : minY - t;
    } else {
        const double t = (minX - xd) * k;
        y = slopeUphill ? minY - t : t + maxY;
    }
    if (slopeIsHazard) y = slopeDirBit(slopeDirection) ? y + -4.0 : y + 4.0;
    return y;
}

// ---- PlayerObject::preSlopeCollision  0x14038F2E0 ----------------------------------
// The flat sides of a slope act like a block: run into its tall side, land on / hit its
// flat top or bottom. Returns true when collidedWithSlopeInternal should not run.
bool SimPlayer::preSlopeCollision(float dt, SimObject& o) {
    if (o.uniqueId == lastSlopeUid) return false;                  // +1672
    const Rect R = o.rect();                                       // v41..v44 (vtable +1168)
    const Rect PR = rect();                                        // v48
    const int t = o.slopeDirection;                                // +1092
    bool hit = false;                                              // v10
    float inset = 0.f;                                             // v11
    const bool tallLeft = (unsigned)(t - 2) <= 2u || t == 6;       // v12
    const bool topFlat = slopeDirBit(t);                           // v14
    const float pad = (isPlatformer && (isOnSlope || wasOnSlope)) ? 5.0f : 0.0f;  // v15
    const float moved = isSideways ? (o.y - o.lastY) : (o.x - o.lastX);           // v17
    const float run = (float)((double)playerSpeed * speedMultiplier * (double)dt); // v19

    bool doWall = true;
    Rect wall{};
    if (tallLeft) {
        if (isGoingLeft && !isPlatformer && run <= moved) doWall = false;
        else if (R.x <= x) doWall = false;
        else {
            hit = true;
            inset = (float)(isGoingLeft && !isPlatformer);
            wall = Rect{ R.x, (float)(pad + inset) + R.y, 1.0f, R.h - (float)((float)(pad + inset) + (float)(pad + inset)) };
        }
    } else {
        if (!isGoingLeft && !isPlatformer && moved <= run) doWall = false;
        else if (x <= R.maxX()) doWall = false;
        else {
            hit = true;
            inset = (float)(!isGoingLeft && !isPlatformer);
            wall = Rect{ (float)(R.w + R.x) - 1.0f, (float)(pad + inset) + R.y, 1.0f,
                         R.h - (float)((float)(pad + inset) + (float)(pad + inset)) };
        }
    }
    if (doWall && PR.intersects(wall)) collidedWithObject(dt, &o, &wall, false);

    // LABEL_40: the flat top (floor-top slopes) or flat bottom.
    const float fx = R.x + inset, fw = R.w - (float)(inset + inset);
    Rect flat = topFlat ? Rect{ fx, (float)(R.y + R.h) - 1.0f, fw, 1.0f } : Rect{ fx, R.y, fw, 1.0f };
    const float flatTop = flat.h + flat.y;
    const bool onFlatSide = topFlat ? !(y < flatTop) : (flatTop >= y);
    if (onFlatSide) {
        hit = true;
        if (PR.intersects(flat)) collidedWithObject(dt, &o, &flat, false);
    } else if (!hit) {
        flag1641 = false;
        if (!isOnSlope && world) {
            world->addSlopeContact(*this, o);                       // +1760 map
            SimObject* cur = world->findObject(preSlopeId);          // +1648
            bool take = false;
            if (!cur) take = true;
            else {
                if ((!cur->slopeUphill || slopeDirBit(cur->slopeDirection)) &&
                    (!o.slopeUphill || slopeDirBit(o.slopeDirection)) && cur->x > o.x) take = true;
                if (cur->slopeUphill && !slopeDirBit(cur->slopeDirection) && o.x > cur->x) take = true;
            }
            if (take) preSlopeId = o.uniqueId;
        }
    }
    if (!R.intersects(PR)) return true;
    return hit;
}

// ---- PlayerObject::collidedWithSlopeInternal  0x14038F810 --------------------------
void SimPlayer::collidedWithSlopeInternal(float dt, SimObject& o, bool forced) {
    if (!forced && preSlopeCollision(dt, o)) return;
    const Rect PR = rect();                                        // v124
    const Rect R = o.rect();                                       // v120..v123
    const float ph = PR.h;                                         // v125
    const bool uphill = o.slopeUphill;                             // v11 (+1088)
    bool down = !uphill;                                           // v12
    bool goingLeft;                                                // v113
    if (!isPlatformer) goingLeft = isGoingLeft;
    else goingLeft = platformerXVelocity < 0.0;
    if (goingLeft) down = uphill;
    const int t = o.slopeDirection;
    const bool ceiling = slopeDirBit(t);                           // v14 / v110
    bool flipFromMove = false;                                     // v115
    bool movedFast = false;                                        // v112
    const float mdx = o.x - o.lastX, mdy = o.y - o.lastY;          // v130/v131
    const float along = isSideways ? mdy : mdx;                    // v16
    const float across = isSideways ? mdx : mdy;                   // v132
    const double speedPerDt = (double)playerSpeed * speedMultiplier;
    if ((double)along > speedPerDt * (double)dt) {
        if (isUpsideDown) flipFromMove = !down;
        else if (down) flipFromMove = true;
        movedFast = true;
        down = !down;
    }
    if (isUpsideDown != isSideways) down = !down;
    const bool was = wasOnSlope;                                   // v18
    if (was) {
        const float r = (float)(isUpsideDown ? -1 : 1) * slopeVelocity;
        if (r > 0.0f && down && slopeCeiling2387 == ceiling && slopeCeiling2387 == isUpsideDown) return;
    }
    const float slopeVy = (float)((double)R.h / ((double)R.w / speedPerDt));   // v21 / v117
    if (was) {
        if ((float)((float)(isUpsideDown ? -1 : 1) * slopeVelocity) > 0.0f && slopeSpeed2360 > slopeVy) return;
    }
    float extra = was ? (float)(4 * (int)down) : (float)down;      // v23

    // How far the slope itself moved this step (falling slopes).
    const float objDrop = isSideways ? (o.lastX - o.x) : (o.lastY - o.y);  // v25
    bool dropping = false;                                         // v28
    if (!isUpsideDown && objDrop > 0.0f) dropping = true;
    if (isUpsideDown && objDrop < 0.0f) dropping = true;
    if (forced || dropping) {
        float d = std::fabs(objDrop);
        const float cap = isPlatformer ? 10.0f : 5.0f;
        if ((float)(cap * dt) <= d) d = cap * dt;
        extra = extra + d;
    }

    const float halfTilt = (float)(ph * 0.5f) / std::cos((float)slopeRotation);   // v35
    const float edge = isUpsideDown ? (float)(halfTilt + y) + extra : (float)(y - halfTilt) - extra;
    if (was) {
        if (isUpsideDown) { if (R.y > edge) return; }
        else if (edge > (float)(R.y + R.h)) return;
    } else {
        const Rect inner{ R.x, R.y + 1.0f, R.w, R.h - 2.0f };
        if (!PR.intersects(inner)) return;
    }

    const float py = y;                                            // v119
    const float minY = R.minY(), maxY = R.maxY();                  // v41 / v43
    const float angle = std::atan(R.h / R.w);                      // v126
    const float halfAlong = (float)(ph / std::cos(angle)) * 0.5f;  // v45
    float lift = 0.0f;                                             // v46
    bool switched = false;                                         // v47
    if (was && lastSlopeUid != o.uniqueId && slopeCeiling2387 != ceiling) {
        switched = true;
        if (!isPlatformer) lift = vehicleSize * 20.0f;
    }
    float snapY = (float)o.slopeYPos(x);                           // v48 (x from line 298, asm-confirmed)
    bool clampedTop = false;                                       // v111
    bool clampedLow = false;                                       // v142
    if (ceiling) {
        const float lo = (float)(minY - (float)(ph * 0.5f)) + lift;
        snapY = (float)(snapY - halfAlong) + lift;
        const float raw = snapY;
        if (lo >= snapY) snapY = lo;
        clampedLow = lo >= raw;
        if (snapY >= maxY) { snapY = maxY; clampedTop = true; }
    } else {
        const float hi = (float)((float)(ph * 0.5f) + maxY) - lift;
        snapY = (float)(snapY + halfAlong) - lift;
        const float raw = snapY;
        if (snapY >= hi) snapY = hi;
        const float capped = snapY;
        clampedLow = raw >= hi;
        if (minY >= snapY) snapY = minY;
        clampedTop = minY >= capped;
    }

    const bool vehicle = isShip || isBird || isDart || isSwing;
    bool overhead = false;                                         // v114: slope above us (relative to gravity)
    bool pushDown = false;                                         // v116
    bool collide = false;                                          // v55
    bool kick = false;                                             // v56
    bool keepVel = false;                                          // v57

    if (ceiling != isUpsideDown) {
        // ---- LABEL_131: the slope is over our head ----
        overhead = true;
        if (down) extra = 0.0f;
        else if (vehicle && jumpBuffered) extra = (float)((int)wasOnSlope + 1);
        const bool soft = !switched && (!vehicle || !down || isPlatformer) && !isOnSlope;   // v58
        if (!isUpsideDown) {
            if (py > snapY) collide = true;
            else if (soft) collide = !(py <= (float)(snapY - extra));
        } else {
            if (!(snapY <= py)) collide = true;
            else if (soft) collide = !((float)(snapY + extra) <= py);
        }
        if (!jumpBuffered && !isPlatformer && (vehicle || isBall) && down && wasOnSlope) keepVel = true;
        if (!(jumpBuffered && !keepVel)) {
            if (vehicle) pushDown = down;
        }
        if (!collide) { kick = false; goto apply; }
        if (vehicle || isBall || isPlatformer || stateHitHead > 0) goto deadly;
        // cube / robot / spider under a ceiling slope
        if ((gameModeChangedTime != 0.0 && totalTime - gameModeChangedTime < 0.10000000149011612) ||
            (lastFlipTime != 0.0 && totalTime - lastFlipTime < 0.10000000149011612)) {
            y = snapY;
            setYVelocity(isUpsideDown ? std::fmax(yVelocity, 2.0) : std::fmin(yVelocity, -2.0), 0);
            isOnGround = false; isOnGround2 = false;
            return;
        }
        {
            bool closeToSurface;
            if (isUpsideDown) closeToSurface = snapY <= (float)(py + 2.0f);
            else closeToSurface = (float)(py - 2.0f) <= snapY;
            if (closeToSurface) { isOnGround = false; isOnGround2 = false; return; }
        }
        // Too far into a ceiling slope: dies (with +3140 set it falls through to LABEL_202).
        if (!flag3140) {
            if (!canRunIntoBlocks) { if (world) world->destroyPlayer(*this, o.uniqueId); }
            else hitWhileProtected = true;
            return;
        }
        kick = false;
    } else {
        // ---- LABEL_89: the slope is under us ----
        bool strict;                                               // v53
        if (switched || !down || isOnSlope) strict = false;
        else if (isRising && !isShip && !isBird && !isDart && !isSwing) strict = false;
        else if (isShip && jumpBuffered) strict = false;
        else strict = true;
        if (!strict) strict = !down && (forced || dropping);
        if (!isUpsideDown) {
            if (snapY > py) collide = true;
            else if (!strict) collide = false;
            else if ((float)(snapY + extra) <= py) collide = false;
            else collide = !isBird || !(yVelocity > 0.0);
        } else {
            if (py > snapY) collide = true;
            else if (!strict) collide = false;
            else if (py <= (float)(snapY - extra)) collide = false;
            else collide = !isBird || !(yVelocity < 0.0);
        }
        if (jumpBuffered && vehicle && (!down || isPlatformer)) {
            kick = true;
            keepVel = !isPlatformer || !switched;
        }
        if (!collide) goto apply;
    }

deadly:
    // LABEL_203: hazard slopes, or a wave hitting a slope while switching.
    if ((o.slopeIsHazard || ((switched || (isDart && stateDartSlide <= 0)) && !isPlatformer && stateHitHead <= 0))
        && !flag3140) {
        if (!canRunIntoBlocks) { if (world) world->destroyPlayer(*this, o.uniqueId); }
        else hitWhileProtected = true;
        return;
    }

apply: {
    // LABEL_214
    const float snapY2 = snapY;                                    // v71 (sideways offset map: TODO)
    bool lowFlag = clampedLow;                                     // v75
    if (was) {
        if ((slopeSnapY == snapY || (isSideways && slopeSnapY2 == snapY2)) &&
            (!isPlatformer || std::fabs(platformerXVelocity) >= 0.10000000149011612)) {
            collide = false;
        } else if (across != 0.0f) {
            if (((clampedLow && slopeClampLow2384) || (clampedTop && slopeClampTop2385)) && !isDashing &&
                (!isPlatformer || std::fabs(platformerXVelocity) > 0.10000000149011612))
                collide = false;
        }
    }
    if (isPlatformer && collide) {
        const Rect nearBox{ PR.x - 2.0f, PR.y - 10.0f, PR.w + 4.0f, ph + 20.0f };
        if (!R.intersects(nearBox)) collide = false;
    }
    if ((down && isDart && jumpBuffered && ceiling == isUpsideDown) || !collide) return;

    // ---- snap onto the slope ----
    currentSlopeId = o.uniqueId;                                   // +1656
    slopeAngleRadians = std::atan(R.h / R.w);                      // +1688
    preSlopeId = currentSlopeId;                                   // +1648 = +1656
    if (world) world->addSlopeContact(*this, o);                   // +1760
    slopeSnapExtra = (double)(float)(halfAlong - (float)(ph * 0.5f)); // +1664
    slopeCeiling2387 = ceiling;
    slopeSnapY = (double)snapY;                                    // +2368
    slopeSnapY2 = (double)snapY2;                                  // +2376
    lastSlopeUid = o.uniqueId;                                     // +1672
    flag1676 = down;
    slopeClampLow2384 = lowFlag;
    slopeClampTop2385 = clampedTop;
    int s = isUpsideDown ? -1 : 1;                                 // v80
    if (!down) s = -s;
    int s1 = movedFast ? -s : s;
    int s2 = goingLeft ? -s1 : s1;
    int s3 = isSideways ? -s2 : s2;
    slopeRotation = (double)(float)((float)((float)s3 * (float)(angle * 57.29578f)) * 0.017453292f);   // +2352
    y = snapY;                                                     // setPosition(x, v48)
    isOnSlope = true;                                              // +2480
    if (!wasOnSlope) { slopeStartTime = totalTime; slopeStartYVel = yVelocity; }   // +1432 / +1384
    maybeUpsideDownSlope = overhead;                               // +2488
    if (!keepVel) {
        if (overhead) {
            setYVelocity(isUpsideDown ? std::fmax(yVelocity, 0.0) : std::fmin(yVelocity, 0.0), 0);
            isOnGround = false; isOnGround2 = false;
            updateCollide(CollideDir::Top, o.uniqueId);            // sub_140393FF0(self, 0, obj)
        } else {
            const float vy = (float)yVelocity;                     // v90
            hitGround(true, o.material, false);                    // sub_14039BF30(self, obj, 0)
            const bool keepUp = isUpsideDown ? !(vy >= -5.0f) : !(vy <= 5.0f);
            if (keepUp) setYVelocity(vy, 0);
            if (isPlatformer && std::fabs(slopeAngleRadians * 57.29578f) > 40.0f && vy < -5.0f &&
                platformerXVelocity > 0.0)
                platformerXVelocity = platformerXVelocity * 0.5;
            updateCollide(CollideDir::Bottom, o.uniqueId);         // sub_140393FF0(self, 1, obj)
            slopeObjectId = o.uniqueId;                            // +1512
            slopeAngle1528 = std::atan(R.h / R.w);                 // +1528
            bool f = o.slopeUphill;                                // +1532
            if (isSideways) f = !f;
            flag1532 = f;
            if (f && slopeAngle1528 >= 1.0f) wallJumpCount = 3;    // +2876
            if (o.x != o.lastX || o.y != o.lastY) {
                bool skip; float a, b;
                if (isUpsideDown) { a = o.x; b = o.lastX; skip = b <= a; }   // as in the pseudocode (x for upside down)
                else { a = o.y; b = o.lastY; skip = a <= b; }
                if (!skip) platformVelY = (double)(float)((float)(a - b) / dt);   // +1584
            }
        }
    }
    if (pushDown) {
        if (isUpsideDown) { if (!(yVelocity >= 2.0)) setYVelocity((float)(-1) * -2.0f, 0); }
        else { if (!(yVelocity <= -2.0)) setYVelocity((float)1 * -2.0f, 0); }
    }
    if (kick) {
        if (isUpsideDown) { if (!(yVelocity <= -2.0)) setYVelocity(-2.0, 0); }
        else { if (!(yVelocity >= 2.0)) setYVelocity(2.0, 0); }
    }
    slopeSpeed2360 = (double)slopeVy;                              // +2360
    float v = std::fmin(1.1f, 0.8f / angle) * (float)(slopeVy * 1.4f);
    if (down && !flipFromMove) v = v * -1.0f;
    const float sv = (float)(isUpsideDown ? -1 : 1) * v;
    slopeVelocity = sv;                                            // +2484
    if (isPlatformer && overhead && isBird) jumpBuffered = false;
    if (vehicle || isBall) slopeVelocity = sv * 0.75f;
    // updateSlopeRotation (0x140390BC0) / ball rotation: visual
}
}

// ---- GJBaseGameLayer::checkCollisions lines 137-153 --------------------------------
void World::slopeBookkeeping(SimPlayer& p) {
    if (p.flag1641) p.preSlopeId = 0; else p.flag1641 = true;
    p.slopeContacts.clear();                                       // sub_14005D290(+1760)
    if (SimObject* a = findObject(p.preSlopeId)) addSlopeContact(p, *a);
    if (SimObject* b = findObject(p.currentSlopeId)) addSlopeContact(p, *b);
}

void World::addSlopeContact(SimPlayer& p, SimObject& o) {
    for (int id : p.slopeContacts) if (id == o.uniqueId) return;
    p.slopeContacts.push_back(o.uniqueId);
}

// collisionCheckObjects case 0x19 (slope objects)
void World::collidedWithSlope(SimPlayer& p, SimObject& o) {
    if (p.isSideways) return;                                      // handleRotatedCollisionInternal  TODO
    p.collidedWithSlopeInternal(stepDt, o, false);
}

// ---- postCollision lines 219-363: leaving a slope ---------------------------------
void SimPlayer::postCollisionSlopes(bool movingLeft, bool movingRight) {
    SimObject* slopeObj = world ? world->findObject(slopeObjectId) : nullptr;   // +1512
    if (slopeObj && slopeObj->disabled) slopeObjectId = 0;
    if (isOnSlope) {
        SimObject* cur = world ? world->findObject(currentSlopeId) : nullptr;    // +1656
        if (cur && !maybeUpsideDownSlope) isOnIce = cur->iceFlag1305;
    }
    if (isOnSlope == wasOnSlope || isOnSlope) return;

    // Just left the slope.
    const double now = totalTime;
    lastSlopeLeaveTime = now;                                      // +2896
    const bool up = isUpsideDown;                                  // v14
    const float sv = slopeVelocity;
    const bool launch = (sv < 0.0f && yVelocity > sv && slopeCeiling2387) ||
                        (sv > 0.0f && sv > yVelocity && !slopeCeiling2387);   // v19
    const bool vehicle = isShip || isBird || isDart || isSwing || isBall;
    if ((!isRising || vehicle) && launch) {
        const double since = now - slopeStartTime;
        double k = 1.0;
        if (since < 0.10000000149011612) k = std::fmax(0.4000000059604645, since * 10.0);
        double boost = (double)sv * k;                             // v22
        const float ang = slopeAngle1528;
        const float side = std::cos(ang) * 5.0f;                   // v24
        if (isPlatformer) {
            const double m = std::fabs(std::tan(ang) * platformerXVelocity) * 1.100000023841858;
            boost = m * (double)(boost < 0.0 ? -1 : 1);
        }
        bool up1;
        if (up) {
            if (!slopeCeiling2387 && flag1676) up1 = boost > yVelocity;
            else up1 = yVelocity > boost;
        } else {
            if (!slopeCeiling2387 || !flag1676) up1 = boost > yVelocity;
            else up1 = yVelocity > boost;
        }
        if (up1 && (!isPlatformer || ((movingLeft || movingRight) &&
                                      std::fabs(platformerXVelocity) >= (float)(side - 1.0f))))
            boostPlayer((float)boost);                             // sub_14039FEE0
    } else {
        const bool downhill = up ? sv > 0.0f : sv < 0.0f;
        if (downhill && !isRising && !jumpBuffered && !stateRingJump && slopeCeiling2387 == up) {
            isOnGround2 = false;
            const int s = up ? -1 : 1;
            double v = (double)s * -slopeSpeed2360;
            const double iv = (double)(int)v;
            if (v != iv) v = std::round((v - iv) * 1000.0) / 1000.0 + iv;
            yVelocity = v;
            isOnGround = false;
            if (!isLocked && !isDashing) {                          // lines 345-353
                isRotating = false; flag1640 = false; rotateSpeed = 0.f;
                if (!isBall) runNormalRotation(false, 1.0f);          // (ball: runBallRotation, not ported)
            }
        }
    }
    // LABEL_69: platformer slide state (+2848/+2841/+2907)  TODO with platformer
    slopeSpeed2360 = 0.0;
    slopeVelocity = 0.0f;
    slopeRotation = 0.0;
    currentSlopeId = 0;
}

// ---- postCollision lines 923-966: the slope we stand on moved away -----------------
void SimPlayer::postCollisionSlopeMoved(float dt) {
    SimObject* so = world ? world->findObject(slopeObjectId) : nullptr;
    bool away = false;                                             // v142
    if (so && !so->flag1304 && (so->x != so->lastX || so->y != so->lastY)) {
        if (isUpsideDown) away = so->y > so->lastY;
        else away = so->lastY > so->y;
    }
    if (collisionLogBottom.empty() || away) {                      // +1464 dictionary empty
        flag1624 = false;
        slopeObjectId = 0;
        if (away) {
            flag1624 = true;
            if (!isSideways) collidedWithSlopeInternal(dt, *so, true);
        }
    }
}

} // namespace pf
