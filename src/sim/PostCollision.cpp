// PostCollision.cpp - port of PlayerObject::postCollision (GD 2.2081 Windows, 0x14038D580).
// Pseudocode: docs/re/pseudo/PlayerObject_postCollision.txt (line numbers below refer to it).
//
// Runs at the end of checkCollisions. Ported here (classic levels):
//   - crushed: touching a ceiling and a floor this step with less than 70% of the player's
//     height between them kills (lines 365-526)
//   - squeezed by one object: the same block in the top and bottom contact logs kills (528-566)
//   - the block we stand on moves away (falling platforms): snap back onto it (830-918)
//   - platforms moving up fast launch the player (967-1013)
//   - end-of-step bookkeeping (1093-1164)
//   - slopes (214-363, 923-966): Slope.cpp
// Not ported yet: platformer side squeeze and carry (569-828, 1015-1091).
#include "World.hpp"
#include <cmath>

namespace pf {

void SimPlayer::postCollision(float dt, bool isHalfTick) {
    float stepScale = dt * 4.0f;                                  // v187
    if (!flag3142) stepScale = isHalfTick ? 0.5f : 1.0f;

    SimObject* standing = world ? world->findObject(collidedObjectId) : nullptr;   // +1544
    if (standing && standing->disabled) { collidedObjectId = 0; standing = nullptr; }
    if (standing) isOnIce = standing->iceFlag1305;
    bool movingLeft = holdingLeft, movingRight = holdingRight;     // v4 / v5
    if (movingLeft && movingRight) { if (leftPressedFirst) movingRight = false; else movingLeft = false; }
    postCollisionSlopes(movingLeft, movingRight);                  // lines 214-363 (Slope.cpp)

    float nudge = 5.0f;                                            // v12

    // ---- crushed between a ceiling and a floor (lines 365-526) --------------------
    if (collidedTopMinY != 0.0 && collidedBottomMaxY != 0.0 && !flag3136) {
        const float frac = isPlatformer ? 0.8f : 0.7f;            // v32
        const Rect pr = rect();
        bool passedThrough = false;                                // v38
        const float gap = (float)std::fabs(collidedTopMinY - collidedBottomMaxY); // v39
        const float py = y;
        if (gap == 0.0f) passedThrough = true;
        else if (!isUpsideDown) {
            const double top = collidedTopMinY;
            if (!(py <= top || lastY <= top)) passedThrough = true;
        } else {
            const double top = collidedTopMinY;
            if (top > py && top > lastY) passedThrough = true;
        }
        // Lines 391-430: platformer on a slope pushes sideways instead.  TODO
        if (!passedThrough && (float)(pr.h * frac) > gap) {
            // Lines 434-502: platformer tries to slide out sideways first.  TODO
            if (!flag3140) {
                if (!playEffects2020) { x = lastX; y = lastY; }
                if (canRunIntoBlocks) hitWhileProtected = true;
                else if (world) world->destroyPlayer(*this, 0);
            }
        }
    }

    // ---- the same object above and below us (lines 528-566) ----------------------
    if (!flag3140 && !collisionLogTop.empty() && !collisionLogBottom.empty()) {
        for (int id : collisionLogTop) {
            if (collisionLogBottom.count(id)) {
                x = lastX; y = lastY;
                if (!canRunIntoBlocks) { if (world) world->destroyPlayer(*this, 0); }
                else hitWhileProtected = true;
                return;
            }
        }
    }

    // Lines 569-828: platformer left/right squeeze and moving-platform carry.  TODO
    const bool carried = false;                                    // v107

    // ---- the block under us moved away (lines 830-918) ----------------------------
    bool movedAway = false;                                        // v124
    if (standing && !standing->flag1304) {
        const float scaleDeltaY = 0.f;                             // getScalePosDelta().y  TODO
        if (!(standing->x == standing->lastX && standing->y == standing->lastY && scaleDeltaY == 0.f)) {
            float cur = isSideways ? standing->x : standing->y;
            float last = isSideways ? standing->lastX : standing->lastY;
            if (isUpsideDown) movedAway = !((float)(cur - scaleDeltaY) <= last);
            else              movedAway = !(last <= (float)(cur + scaleDeltaY));
        }
    }
    float dtUsed = dt;                                             // v130
    if (collisionLogBottom.empty() || movedAway) {
        flag1624 = false;
        SimObject* obj = standing;                                 // v129
        collidedObjectId = 0;
        if (obj && movedAway) {
            if (isPlatformer) nudge = 10.0f;
            dtUsed = dt;
            float reach = nudge * dt;                              // v131
            if (obj->flag1308) reach = dt * 20.0f;
            const Rect orect = obj->rect();
            const Rect pr = rect();
            Rect ext = orect;
            if (isSideways) ext.w = ext.w + reach; else ext.h = ext.h + reach;
            bool close;
            if (isUpsideDown) {
                const float a = isSideways ? orect.minX() : orect.minY();
                const float b = isSideways ? pr.maxX() : pr.maxY();
                close = reach > (float)(a - b);
                if (isSideways) ext.x = ext.x - reach; else ext.y = ext.y - reach;
            } else if (isSideways) {
                close = reach > (float)(pr.minX() - orect.maxX());
            } else {
                close = reach > (float)(pr.minY() - orect.maxY());
            }
            bool touch = pr.intersects(ext);
            SimObject* target = obj;
            if (!touch && collidedObject2Id != 0) {
                touch = true;
                target = world ? world->findObject(collidedObject2Id) : obj;
            }
            if (close && touch && target) {
                flag1624 = true;
                collidedWithObject(0.0f, target, nullptr, true);
            }
        }
    }
    (void)dtUsed;
    postCollisionSlopeMoved(dt);                                   // lines 923-966 (Slope.cpp)

    // ---- launched by a platform moving up (lines 967-1013) ------------------------
    if (platformVel1592 != 0.0 && stateBoostX <= 0) {
        const double v = platformVel1592, prev = platformVelY;
        const float diff = (float)std::fabs(v - prev);
        if (diff > (float)(stepScale * 0.5f)) {
            if (isUpsideDown) {
                if (v < -5.0 && prev > v) {
                    platformVel1592 = std::fmax(std::fmin(v, 20.0), -20.0);
                    if (!(yVelocity < platformVel1592)) boostPlayer((float)platformVel1592);
                    collidedObjectId = 0; slopeObjectId = 0;       // +1544 / +1512
                }
            } else if (v > 5.0 && v > prev) {
                platformVel1592 = std::fmax(std::fmin(v, 20.0), -20.0);
                if (!(platformVel1592 < yVelocity)) boostPlayer((float)platformVel1592);
                collidedObjectId = 0; slopeObjectId = 0;
            }
        }
    }

    // Lines 1015-1091: platformer x carry.  TODO

    // ---- bookkeeping (lines 1093-1164) -------------------------------------------
    collidedObject2Id = 0;
    const double v1576 = platformVelPrev1576;
    if (v1576 != 0.0) lastPlatformTime2592 = totalTime;
    if (platformVel1600 == 0.0 || v1576 != 0.0) platformVel1600 = v1576;
    else if (totalTime - lastPlatformTime2592 >= 0.03333333507180214) platformVel1600 = 0.0;
    platformVelPrev1576 = 0.0;
    platformVel1592 = platformVelY;
    platformVelY = 0.0;
    platformVel1616 = platformVel1608;
    platformVel1608 = 0.0;
    if (!carried) platformerCarry2864 = 0.0;
    if (isOnGround2) flag2832 = false;
    if (!isOnSlope && !wasOnSlope) {
        lastSlopeUid = 0;                                          // line 1116
        // events 76/77/78 when falling speed crosses 2 / 7 / 14 (event triggers only)
        const int s = isUpsideDown ? 1 : -1;
        if ((double)s * yVelocity > 2.0 && (double)s * fallSpeed < 2.0) event(76);
        if ((double)s * yVelocity > 7.0 && (double)s * fallSpeed < 7.0) event(77);
        if ((double)s * yVelocity > 14.0 && !((double)s * fallSpeed >= 14.0)) event(78);
    }
    fallSpeed = yVelocity;
    --reverseRelated;
}


} // namespace pf
