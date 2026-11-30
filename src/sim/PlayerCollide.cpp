// PlayerCollide.cpp - port of PlayerObject::collidedWithObject / collidedWithObjectInternal
// (GD 2.2081 Windows, 0x1403919B0 / 0x140391A70). Pseudocode:
// docs/re/pseudo/PlayerObject_collidedWithObjectInternal.txt (line numbers below refer to it).
//
// Decides, for one solid block touching the player: land on top, hit it from below,
// get carried by it (moving blocks), or die (inner hitbox inside the block).
// Not ported yet: slope adjacency (lines 460-548), platformer side walls (lines 1288-1428),
// scale-animation offset (getScalePosDelta).
#include "World.hpp"
#include <cmath>

namespace pf {

bool SimPlayer::collidedWithObject(float dt, SimObject* objArg, const Rect* given, bool skipCheck) {
    if (isSideways) {
        // handleRotatedCollisionInternal 0x14038F140  TODO
        return false;
    }

    // ---- setup (lines 274-347) ----------------------------------------------------
    SimObject* obj = given ? nullptr : objArg;                      // v12
    const Rect pr = rect();                                          // v255..v258
    const Rect orect = given ? *given : (objArg ? objArg->rect() : Rect{}); // v264
    const float ph = pr.h, pw = pr.w;

    float sideInset = 5.0f;                                          // v261
    double margin = (!isPlatformer || wasOnSlope || isOnSlope) ? 10.0 : 5.0; // v269 / v17
    if (stateScale > 0) margin = 15.0;
    const int sgn = isUpsideDown ? -1 : 1;
    double snap = (double)sgn * margin;                              // v20
    const bool flying4 = isShip || isBird || isDart || isSwing;
    if (flying4 && !isPlatformer) snap = (float)((float)sgn * 6.0f);
    if (wasOnSlope) snap = snap + (double)sgn * slopeSnapExtra;
    const bool objFlag = obj ? obj->flag1301 : false;                // v277

    // ---- moving block (lines 349-408) ------------------------------------------
    bool fastObj = false;        // v260
    bool objMovedTowards = false;// v248  (moved into the player's "up")
    bool objMovedAway = false;   // v250
    float objVel = 0.f;          // v259
    if (objArg && dt > 0.f) {
        float last, cur, pv;
        if (isSideways) { last = objArg->lastX; cur = objArg->x; pv = x; }
        else            { last = objArg->lastY; cur = objArg->y; pv = y; }
        const float scaleDelta = 0.f;                                // getScalePosDelta  TODO
        if (scaleDelta != 0.f) { if (cur <= pv) last = last - scaleDelta; else last = last + scaleDelta; }
        if (objArg->x != objArg->lastX || objArg->y != objArg->lastY) {
            bool handled = false;
            if (isUpsideDown) {
                if (last <= cur) { if (cur != last) objMovedAway = true; handled = true; }
            } else if (cur <= last) {
                if (!(last <= cur)) objMovedAway = true;
                handled = true;
            }
            if (!handled) {
                const float v = (float)(cur - last) / dt;
                objVel = v;
                const double av = std::fabs(v);
                fastObj = av > 5.0;
                snap = snap + (double)sgn * av;
                if (!isPlatformer) platformVelY = v;
                objMovedTowards = true;
            }
        }
    }

    // ---- lines 410-455 ------------------------------------------------------------
    if (!isPlatformer) sideInset = 0.f;
    const bool canHead = (stateHitHead > 0 || isPlatformer || stateFlipGravity > 0) && !objFlag; // v246
    const double moved = isSideways ? (double)(float)(x - lastX) : (double)(float)(y - lastY);   // v36
    const int s37 = isUpsideDown ? -1 : 1;
    const double feet = (double)(float)(y - (float)((float)(ph * 0.5f) * (float)s37)) + snap;    // v39
    const double feetPrev = feet - moved;                                                     // v40
    const int s43 = isUpsideDown ? 1 : -1;
    const double head = (double)(float)(y - (float)((float)s43 * (float)(ph * 0.5f))) - snap;    // v44
    const double headPrev = head - moved;                                                     // v45
    const bool movingAway = isUpsideDown ? moved < 0.0 : moved > 0.0;                         // v242
    const double MinY = orect.minY(), MaxY = orect.maxY();

    bool landedFlag = false;     // v279
    bool stillOpen = true;       // v251 (nothing resolved yet -> death check at the end)
    bool v245 = false, v244 = false, v241 = false;  // slope adjacency results  TODO
    bool v243 = false;           // platformer breakable from below
    bool v72 = false, v249 = false, v162 = false, v108 = false, v71 = false, v109 = false;
    const bool breakable = obj && obj->type == ObjType::Breakable;  // v69
    const bool isCube = !(isShip || isBird || isDart || isSwing || isBall || isRobot || isSpider); // v247
    const bool flyOrBall = isShip || isBird || isDart || isSwing || isBall;
    const Rect narrow{ pr.x + (float)(sideInset * 0.5f), pr.y, pw - sideInset, ph };   // v276
    int id = 0;
    double v78 = 0.0;

    auto logTop = [&](double val, bool useMax) {
        double v = val;
        if (collidedTopMinY != 0.0) v = useMax ? std::fmax(collidedTopMinY, v) : std::fmin(collidedTopMinY, v);
        collidedTopMinY = v;
        if (id != 0 && id != lastCollisionTop) { lastCollisionTop = id; collisionLogTop.insert(id); }
    };
    auto logBottom = [&](double val, bool useMax) {
        double v = val;
        if (collidedBottomMaxY != 0.0) v = useMax ? std::fmax(collidedBottomMaxY, v) : std::fmin(collidedBottomMaxY, v);
        collidedBottomMaxY = v;
        if (id != 0 && id != lastCollisionBottom) { lastCollisionBottom = id; collisionLogBottom.insert(id); }
    };
    auto standOn = [&] {
        if (objArg) {
            collidedObjectId = objArg->uniqueId;
            if (objArg->stick1309) stateBoostX = 2;
            if (objArg->stick1310) stateBoostY = 2;
        }
        platformVelY = objVel;
    };
    auto landOrSnap = [&](bool nf) {
        if (!canHead || v71) { v162 = landedFlag; if (landedFlag) hitGroundNoJump(nf); else hitGround(obj != nullptr, obj ? obj->material : 0, nf); }
        else { yVelocity = 0.0; v162 = landedFlag; }
    };

    if (isDart && stateDartSlide <= 0) goto L254;                 // the wave never lands on blocks
    // Lines 460-548: slope adjacency (only when on or next to a slope).  TODO with slopes

    // ---- which side? (lines 557-625) --------------------------------------------
    if (!isUpsideDown || (flyOrBall && !objFlag)) {
        v71 = true;
        if (!isUpsideDown) {
            if (MinY >= feet || MinY >= feetPrev) { v72 = true; goto L151; }
            goto L160;
        }
    } else {
        v71 = false;
    }
    if (feet < MaxY && feetPrev < MaxY) goto L160;
    v72 = true;
L151:
    landedFlag = true;
    if (isPlatformer && breakable && movingAway && !maybeTouchedBreakableBlock) { v243 = true; goto L162; }
    goto L161;
L160:
    v72 = false;
L161:
    landedFlag = v72;
    v243 = false;
    if (!isPlatformer) goto L_after169;
L162:
    if (isOnSlope || wasOnSlope) {
        const bool usd = maybeUpsideDownSlope;
        if (v72) { if (!usd) v245 = false; }
        else if (usd) v245 = false;
    }
    if (!skipCheck && !narrow.intersects(orect)) goto L254;
L_after169:
    v249 = v72;

    // ---- top surface (lines 627-916) ----------------------------------------------
    {
        bool skipTop;
        if (!v71 && !canHead) skipTop = true;
        else {
            const double a = isUpsideDown ? head : feet;
            const double b = isUpsideDown ? headPrev : feetPrev;
            skipTop = (a < MaxY && b < MaxY);
        }
        if (skipTop) { v108 = true; goto L245; }
    }
    if (isUpsideDown && isBird && breakable && !isPlatformer) {
        if (innerRect().intersects(orect)) goto L569;
        goto L243;
    }
    v78 = yVelocity;
    if ((v78 <= 0.0 || wasOnSlope || fastObj) && (!v245 || !v244)) {
        if (v72 && (double)sgn * v78 > 0.0) event(6);
        y = (float)(ph * 0.5f) + (float)MaxY;
        if (isCube) checkSnapJumpToObject(obj);
        landOrSnap(isUpsideDown && flying4);
        if (obj) id = obj->uniqueId;
        if (isUpsideDown) {
            if (v162) { if (!breakable && !objFlag) logTop(MaxY, true); goto L554; }
            logBottom(MinY, false);
        } else {
            if (v162) { if (!breakable && !objFlag) logTop(MinY, false); goto L554; }
            logBottom(MaxY, true);
        }
        standOn();
L554:
        if (isCube && stateNoAutoJump > 0 && padRingRelated) jumpBuffered = false;
        if (flying4 && objMovedTowards) {
            if (!v162) goto L567;
            setYVelocity(platformVelY, 0);
            goto L566;
        }
L565:
        if (!v162) goto L567;
L566:
        didHitHead();
L567:
        if (v243) { maybeTouchedBreakableBlock = true; goto L569; }
        return true;
    }
    if (isUpsideDown) {
        if (!v72 || !objMovedAway) goto L243;
        const float keep = (float)yVelocity;
        y = (float)(ph * 0.5f) + (float)MaxY;
        hitGroundNoJump(isUpsideDown && flying4);
        if (!breakable && !objFlag) { id = obj ? obj->uniqueId : 0; logTop(MaxY, isUpsideDown); }
        setYVelocity(keep, 0);
        setYVelocity(std::fmax(yVelocity, platformVelY + 1.0), 0);
        didHitHead();
        if (v243) { maybeTouchedBreakableBlock = true; if (world && obj) world->destroyObject(*obj); }
    } else {
        if (v72 || !objMovedTowards) goto L243;
        y = (float)(ph * 0.5f) + (float)MaxY;
        hitGround(obj != nullptr, obj ? obj->material : 0, isUpsideDown && flying4);
        id = obj ? obj->uniqueId : 0;
        logBottom(MaxY, !isUpsideDown);
        standOn();
        setYVelocity(v78, 0);
        setYVelocity(std::fmax(yVelocity, platformVelY), 0);
    }
    v72 = landedFlag;
L243:
    v108 = false;
    stillOpen = false;

    // ---- bottom surface / head (lines 921-1287) --------------------------------
L245:
    if (isUpsideDown || (flyOrBall && !objFlag)) v109 = true;
    else { v109 = false; if (!canHead) goto L254; }
    if (!v108) goto L254;
    {
        const double hd = isUpsideDown ? feet : head;
        const double hdPrev = isUpsideDown ? feetPrev : headPrev;
        const int oid = obj ? obj->uniqueId : 0;                      // v121
        if (MinY < hd && MinY < hdPrev) {
            // Deep overlap: only keep going if it is the block we touched last step.
            if (isUpsideDown) { if (oid != prevCollisionA) goto L254; goto L270; }
            if (oid != prevCollisionB) goto L254;
        }
    }
    if (!isUpsideDown && isBird && breakable && !isPlatformer) {
        if (innerRect().intersects(orect)) goto L569;
        goto L338;
    }
L270:
    if ((yVelocity >= 0.0 || (isPlatformer && platformVel1592 > 0.0) || wasOnSlope || fastObj) && (!v245 || !v241)) {
        if (v72 && (double)sgn * yVelocity > 0.0) event(6);
        y = (float)MinY - (float)(ph * 0.5f);
        if (isCube) checkSnapJumpToObject(obj);
        v71 = v109;                                                   // same test, other side
        landOrSnap(!isUpsideDown && flying4);
        if (obj) id = obj->uniqueId;
        if (isUpsideDown) {
            if (v162) { if (!breakable && !objFlag) logTop(MaxY, true); goto L402; }
            logBottom(MinY, false);
        } else {
            if (v162) { if (!breakable && !objFlag) logTop(MinY, false); goto L402; }
            logBottom(MaxY, true);
        }
        standOn();
L402:
        if (isCube && stateNoAutoJump > 0 && padRingRelated) jumpBuffered = false;
        if (flying4 && objMovedTowards) {
            if (v162) {
                double v = platformVelY;
                const double whole = (double)(int)v;
                yVelocity = (v == whole) ? v : std::round((v - whole) * 1000.0) / 1000.0 + whole;
                didHitHead();
            }
            goto L567;
        }
        goto L565;
    }
    if (!isUpsideDown) {
        landedFlag = v249;
        if (v249 && objMovedAway) {
            const double keep = yVelocity;
            y = (float)MinY - (float)(ph * 0.5f);
            hitGroundNoJump(false);
            if (!breakable && !objFlag) { id = obj ? obj->uniqueId : 0; logTop(MinY, isUpsideDown); }
            setYVelocity(keep, 0);
            setYVelocity(std::fmin(yVelocity, platformVelY - 1.0), 0);
            didHitHead();
            if (v243) { maybeTouchedBreakableBlock = true; if (world && obj) world->destroyObject(*obj); }
        }
        goto L338;
    }
    if (v72 || !objMovedTowards) goto L338;
    {
        const double keep = yVelocity;
        y = (float)MinY - (float)(ph * 0.5f);
        hitGround(obj != nullptr, obj ? obj->material : 0, isUpsideDown && flying4);
        id = obj ? obj->uniqueId : 0;
        logBottom(MinY, !isUpsideDown);
        standOn();
        setYVelocity(keep, 0);
        setYVelocity(std::fmin(yVelocity, platformVelY), 0);
    }
L338:
    stillOpen = false;

L254:
    // Lines 1288-1428: platformer side walls.  TODO (needs updateCollideLeft/Right)

    // ---- nothing resolved: is the inner hitbox inside the block? (lines 1432-1498) ----
    if (!stillOpen || isPlatformer || objFlag) return false;
    if (!innerRect().intersects(orect)) return false;
    if (landedFlag && lastFlipTime != 0.0 && totalTime - lastFlipTime < 0.10000000149011612) {
        y = isUpsideDown ? (float)(ph * 0.5f) + (float)MaxY : (float)MinY - (float)(ph * 0.5f);
        hitGround(obj != nullptr, obj ? obj->material : 0, true);
        isOnGround2 = false;
        return true;
    }
    if (!isSpider || innerRect().maxX() <= orect.maxX() || lastSpiderFlipTime == 0.0 ||
        totalTime - lastSpiderFlipTime >= 0.03999999910593033) {
        if (obj && obj->type == ObjType::Breakable) goto L569;
        if (!canRunIntoBlocks) { if (world) world->destroyPlayer(*this, 0); return true; }
        if (!flag3140) { hitWhileProtected = true; return true; }
        return false;
    }
    return true;

L569:
    if (world && obj) world->destroyObject(*obj);
    return true;
}

} // namespace pf
