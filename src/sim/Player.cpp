// Player.cpp - port of PlayerObject::update (GD 2.2081 Windows, 0x140388D80).
//
// Only the parts that change physics state are ported. Colours, particles, streaks,
// robot/spider sprite animation and textures are left out (they never feed back into
// position or velocity). Line numbers in comments point at the IDA pseudocode in
// docs/re/pseudo/PlayerObject_update.txt.
#include "World.hpp"
#include <cmath>
#include <utility>

namespace pf {

void SimPlayer::update(float dt) {
    const double dtD = dt;          // v3
    const float dt09 = dt * 0.9f;   // v4 (float multiply, kept float on purpose)

    // Lines 192-215: clamp velocities.
    if (yVelocity > 1000.0) yVelocity = 1000.0;
    else if (yVelocity < -1000.0) yVelocity = -1000.0;
    if (isPlatformer) {
        if (platformerXVelocity > 1000.0) platformerXVelocity = 1000.0;
        else if (platformerXVelocity < -1000.0) platformerXVelocity = -1000.0;
    }

    // Line 216: a dead player does nothing, not even the end-of-tick bookkeeping.
    if (isDead) return;

    lastX = x; lastY = y;           // line 221
    yDeltaThisTick = 0.f;           // line 222

    if (!isLocked) {                // line 223 (locked jumps straight to LABEL_104)
        updateJump(dt09);           // line 225
        int holdSign = -1;          // v27

        // Lines 593-685: force (e.g. force blocks), applied while stateForce > 0.
        if (stateForce > 0) {
            float mult = 1.0f;
            if (isShip) mult = 0.47f;
            else if (isBird) mult = 0.58f;
            else if (isSwing) mult = 0.4f;
            else if (isBall) mult = 0.6f;
            else if (isSpider) mult = 0.6f;
            else if (isRobot) mult = 0.9f;
            if (vehicleSize != 1.0f) {
                if (isShip) mult = 0.5875f;
                else if (isBird) mult = 0.72499996f;
                else if (isSwing) mult = 0.61538464f;
            }
            const double f = (float)((float)(dt09 * forceY) * mult);   // v31
            setYVelocity(f + yVelocity, /*type TODO: register r8d, unknown*/ 0);
            if (f != 0.0) boostActive = true;
            // Line 684 only adds to a robot-fire timer (+2096): visual, skipped.
            if (isPlatformer) {     // LABEL_54
                const float fx = forceX;
                platformerXVelocity = (float)(fx * dt09) + platformerXVelocity;
                if (fx != 0.f) affectedByForces = true;
                // Lines 654-680 set a cube spin speed (+1824/+1832). TODO when porting updateRotation.
            }
        }

        // LABEL_76
        if (isDashing) yVelocity = 0.0;
        const double dt09D = dt09;                       // v40
        double dy = dt09D * yVelocity;                   // v41
        if (isPlatformer) updateMove(dt09 /*TODO: arg lost in pseudocode*/);

        const double xSpeed = isPlatformer ? platformerXVelocity
                                           : (double)playerSpeed * speedMultiplier;  // v43
        double dx = xSpeed * dtD;                        // v44
        const double maxShift = dx * 0.019999999552965164; // v45 (0.02f widened to double)

        if (isDart && !isDashing) {
            // Wave: moves diagonally, same distance up/down as it moves forward.
            const double gravSign = isUpsideDown ? -1.0 : 1.0;
            if (jumpBuffered) holdSign = 1;
            dy = (std::fabs(dx) * gravSign) * (double)holdSign;
            if (vehicleSize != 1.0f) dy = dy + dy;       // mini wave is twice as steep
        } else if (isDashing) {
            if (isPlatformer) {
                dx = dt09D * dashX;
                dy = dashY * dt09D;
                platformerXVelocity = dashX;
                yVelocity = dashY;
            } else {
                dy = dashY * dx;
            }
        }

        // LABEL_95
        yDeltaThisTick = (float)dy;
        if (isGoingLeft && !isPlatformer) dx = dx * -1.0;
        double mx = dx + extraX;                         // v51
        if (isSideways) std::swap(mx, dy);
        // CCPoint(float, float) then CCPoint::operator+ (float adds).
        x = x + (float)mx;
        y = y + (float)dy;

        extraX = 0.0;
        if (pendingX != 0.0) {
            double s = std::fmin(std::fabs(pendingX), maxShift);
            if (pendingX <= 0.0) s = -s;
            extraX = s;
            pendingX = pendingX - s;
        }
    }

    // LABEL_104 .. LABEL_134: particles/visuals skipped. Lines 507-547: bookkeeping.
    stateJumpBuffered = jumpBuffered;
    stateRingJump2 = stateRingJump;
    touchedRing = touchedCustomRing = touchedGravityPortal = maybeTouchedBreakableBlock = false;
    --stateNoAutoJump;
    --stateDartSlide;
    --stateFlipGravity;
    --stateHitHead;
    --stateOnGround;
    --stateBoostX; --stateBoostY; --maybeStateForce2; --stateScale;  // TODO confirm xmmword_140623F50 == {1,1,1,1}
    --stateForce;
    forceX = 0.f; forceY = 0.f;
    forceBlocksUsed.clear();                       // m_jumpPadRelated (+2968)

    if (isPlatformer && isDashing && dashRingDuration > 0.f &&
        totalTime - dashStartTime > dashRingDuration) {
        stopDashing();
        jumpBuffered = false;
    }
}

// ============================================================================
// PlayerObject::updateJump  0x14038B900  (docs/re/pseudo/PlayerObject_updateJump.txt)
// Gravity, jumping, and flying-mode thrust. dt here is update()'s dt * 0.9f.
// ============================================================================
void SimPlayer::updateJump(float dt) {
    // Lines 112-120: if both platformer directions are held, the later one wins.
    bool left = holdingLeft, right = holdingRight;                       // v4, v5
    if (left && right) { if (leftPressedFirst) right = false; else left = false; }

    // Lines 121-126: platformer, standing on a steep slope -> not on ground.
    if (isPlatformer && isOnSlope) {
        const float deg = std::fabs(slopeAngleRadians * 57.29578f);
        if (deg >= 80.0f || (deg >= 40.0f && currentSlopeFlag1305)) isOnGround = false;
    }

    // Lines 127-132: anti-cheat values. The rand() call matters: it advances the RNG.
    anticheatGround = isOnGround ? 0xD5 : 0;
    anticheatRand = (int)(float)((float)((float)callRand() / 32767.0) * 1000.0);
    anticheatSum = anticheatRand + anticheatGround;

    float grav = (float)gravity;                                         // v10
    bool jumpInput = jumpBuffered;                                       // v11
    if (isRobot) jumpInput = stateRingJump && jumpBuffered;
    if (isBall || isShip || isBird || isDart || isSwing || isSpider) grav = 0.958199f;
    float gravNoMod = grav;                                              // v14 (before gravity mod)
    if (gravityMod != 1.0f) grav = grav * gravityMod;
    float sizeDiv = 1.0f;                                                // v16
    float fallCap = 0.8f;                                                // v18
    if (vehicleSize != 1.0f) sizeDiv = 0.8f;

    // ------------------------------------------------------------------ flying
    if (isShip || isBird || isDart || isSwing) {
        if (vehicleSize != 1.0f) sizeDiv = 0.85f;
        const float upLim = 8.0 / sizeDiv;                               // v64
        const float downLim = -6.4f / sizeDiv;                           // v65
        bool keepBoost;
        if (isUpsideDown) {
            const double v = yVelocity;
            keepBoost = (v > 0.0 || v <= (float)-upLim) && (v < 0.0 || (float)-downLim <= v);
        } else {
            const double v = yVelocity;
            keepBoost = (v < 0.0 || upLim <= v) && (v > 0.0 || v <= downLim);
        }
        if (!keepBoost) boostActive = false;

        // LABEL_203
        if (!isShip) {
            float thrust;                                                // v91
            if (isBird) {
                if (stateRingJump && jumpBuffered) {                     // UFO click
                    stateRingJump = false;
                    const float base = (vehicleSize != 1.0f) ? 8.0f : 7.0f;
                    double target; bool already;
                    if (isUpsideDown) { target = (float)((float)(base * -1.0) * sizeDiv); already = yVelocity <= target; }
                    else              { target = (float)(sizeDiv * base);          already = target <= yVelocity; }
                    if (!already) {
                        setYVelocity(target, 0);
                        if (wasOnSlope || isOnSlope) {
                            const float sv = slopeVelocity;
                            if (sv > 0.f) {
                                const float cap = yVelocity * 1.399999976158142;
                                setYVelocity((float)(sv * 0.5) + yVelocity, 0);
                                setYVelocity(std::fmin(yVelocity, (double)cap), 0);
                            }
                        }
                    }
                    event(15);
                }
                // TODO(disasm): when playerIsFallingBugged() is true the pseudocode leaves this
                // multiplier unassigned (register value). 1.0 is a guess until we see the asm.
                float gravMul = playerIsFallingBugged() ? 1.0f : 1.2f;  // v89
                const int s = isUpsideDown ? -1 : 1;
                float t = (float)s * (float)(dt * grav);
                t = t * gravMul;
                t = (float)(t * 0.5);
                thrust = t / sizeDiv;
            } else if (!isSwing) {
                // Wave: velocity is set straight to +-8 then to +-(x speed). update() moves the
                // wave by |dx| anyway, so this mostly matters for anything reading yVelocity.
                const int g = isUpsideDown ? -1 : 1;
                const int h = jumpBuffered ? 1 : -1;
                setYVelocity((float)((float)g * 8.0f * (float)h), 0);
                setYVelocity((double)playerSpeed * speedMultiplier * (double)g * (double)h, 0);
                if (jumpBuffered != wasJumpBuffered) event(jumpBuffered ? 21 : 22);
                goto clampFlying;
            } else {
                if (stateRingJump && jumpBuffered) {                     // swing click
                    stateRingJump = false;
                    const float keep = (float)yVelocity;
                    flipGravity(!isUpsideDown, true);
                    setYVelocity((float)(keep * 0.8f), 0);
                    event(20);
                }
                sizeDiv = 1.0f;
                fallCap = 1.0f;
                const float m = (vehicleSize != 1.0f) ? 0.6f : 0.4f;
                const int s = isUpsideDown ? -1 : 1;
                thrust = (float)((float)s * (float)(dt * grav)) * m;
            }
            setYVelocity((double)(float)-thrust + yVelocity, 0);
            if (jumpBuffered) isOnGround2 = false;
            goto clampFlying;
        }

        // Ship.
        {
            float dir = 0.8f;                                            // v68
            bool hold = false;                                           // v69
            bool reachLabel216 = false;
            if (jumpBuffered && !boostActive) {
                dir = -1.0f; hold = jumpBuffered; reachLabel216 = true;
            } else if (!jumpBuffered && !boostActive) {
                // goto LABEL_213
            } else {
                // boost active: thrust direction depends on where we're heading
                const bool towardsGround = isUpsideDown ? !(yVelocity <= 0.0) : (yVelocity < 0.0);
                if (towardsGround) dir = -1.0f;
            }
            if (!reachLabel216) {                                        // LABEL_213
                hold = jumpBuffered;
                if (!hold && !playerIsFallingBugged()) dir = 1.2f;
            }
            // LABEL_216
            if (isPlatformer) grav = grav * 0.8f;
            if (dir >= 0.0f) gravNoMod = grav;
            float mul = 0.4f;                                            // v70
            if (hold && playerIsFallingBugged()) mul = 0.5f;
            const int s = isUpsideDown ? -1 : 1;
            float a = (float)s * (float)(dt * gravNoMod);
            a = a * dir;
            a = a * mul;
            a = a / sizeDiv;
            setYVelocity((double)(float)-a + yVelocity, 0);
            if (jumpBuffered) isOnGround2 = false;
            if (jumpBuffered != wasJumpBuffered) event(jumpBuffered ? 16 : 17);
        }

    clampFlying:                                                          // LABEL_280
        if (!boostActive && !isDart) {
            const double v = yVelocity;
            double top;
            if (isUpsideDown) {
                setYVelocity(std::fmax(v, (double)(float)(-8.0 / sizeDiv)), 0);
                top = (float)((float)(fallCap * 8.0) / sizeDiv);
            } else {
                setYVelocity(std::fmax(v, (double)(float)((float)(fallCap * -8.0) / sizeDiv)), 0);
                top = (float)(8.0 / sizeDiv);
            }
            setYVelocity(std::fmin(yVelocity, top), 0);
        }
        if (playerIsFallingBugged()) isRising = false;
        goto done;
    }

    // ------------------------------------------------------- cube/ball/robot/spider
    {
        float modeMul = 1.0f;                                            // v19
        if (isBall) modeMul = 0.6f;
        else if (isSpider) modeMul = 0.6f;
        else if (isRobot) modeMul = 0.9f;

        // Lines 390-404: platformer wall-jump state.
        bool wallSide;                                                   // v12
        bool canJump;                                                    // v21
        if ((!platformerMovingLeft || left) && (!platformerMovingRight || right)) {
            wallSide = false; canJump = true;
        } else {
            wallSide = true;
            if (isSlidingRight != platformerMovingLeft && !flag1532) wallJumpCount = 0;
            canJump = wallJumpCount < 2;
        }

        // LABEL_49: jump?
        if (jumpInput && isOnGround) {
            if (isSpider) {
                if (!isDashing) { spiderTestJump(wallSide); goto done; }
            } else if (!isDashing && !(isPlatformer && !canJump)) {
                isRising = true;
                isOnGround2 = false;
                isOnGround = false;
                stateRingJump = false;
                releasedSinceJump = false;
                robotBoostTime = 0.0;
                if (!platformerMovingLeft && !platformerMovingRight && wallJumpCount > 0) {
                    wallJumpCount = 0;
                    wallJumpTime = totalTime;
                }
                float jv = (float)jumpVelocity;                          // v23
                if (isRobot) jv = jv * 0.5;
                if (anticheatSum - anticheatRand != 213) { jv = 9999.0f; boostActive = true; } // anti-cheat
                if (isPlatformer && wallSide) {
                    const double ax = std::fabs(platformerXVelocity);
                    const double base = (double)playerSpeed * speedMultiplier;
                    if (isMoving && ax > base) jv = ax / base + jv;
                    else if (wallJumpCount > 0) jv = jv * (float)(1.0 - (float)((float)wallJumpCount * 0.3f));
                    ++wallJumpCount;
                }
                const int g = isUpsideDown ? -1 : 1;
                setYVelocity((float)((float)((float)g * jv) * sizeDiv), 0);
                if (wasOnSlope || isOnSlope) {
                    const float sv = slopeVelocity;
                    const int g2 = isUpsideDown ? -1 : 1;
                    if ((float)((float)g2 * sv) > 0.0f && (!isPlatformer || std::fabs(platformerXVelocity) > 4.0)) {
                        const double v0 = yVelocity;
                        const float cap = v0 * 1.399999976158142;
                        const double since = totalTime - slopeStartTime;
                        double k = 1.0;
                        if (since < 0.10000000149011612) k = std::fmax(0.4000000059604645, since * 10.0);
                        float add = sv * k;
                        if (isBall) add = slopeVelocity;
                        setYVelocity((float)(add * 0.25) + v0, 0);
                        setYVelocity(isUpsideDown ? std::fmax(yVelocity, (double)cap)
                                                  : std::fmin(yVelocity, (double)cap), 0);
                    }
                }
                incrementJumps();
                if (isBall) {
                    flipGravity(!isUpsideDown, true);
                    yVelocity = yVelocity * 0.6000000238418579;
                    jumpBuffered = false;
                } else if (!isRobot && !isSpider && !isLocked && !isDashing) {
                    isRotating = false; flag1640 = false; rotateSpeed = 0.f;   // lines 541-547
                    runNormalRotation(false, 1.0f);                          // 0x14038D220 (speed: GUESS 1.0)
                }
                event(isRobot ? 13 : (isBall ? 19 : 12));
                goto done;
            }
        }

        // LABEL_117: rising after a jump.
        if (isRising) {
            if (isRobot && jumpBuffered && !releasedSinceJump) {
                const double t = robotBoostTime;
                if (t < 1.5) {
                    robotBoostTime = (float)(dt * 0.1f) + t;
                    const int s = isUpsideDown ? -1 : 1;
                    setYVelocity((float)((float)((float)s * (float)(dt * grav)) * modeMul) + yVelocity, 0);
                }
            }
            const int s = isUpsideDown ? -1 : 1;
            setYVelocity(yVelocity - (float)((float)((float)s * (float)(dt * grav)) * modeMul), 0);
            if (isRobot && releasedSinceJump && !wasRobotJump) event(14);
            bool stop = playerIsFallingBugged();
            if (!stop && isPlatformer)
                stop = isUpsideDown ? (yVelocity >= 0.0) : (yVelocity <= 0.0);
            if (stop) {
                isRising = false;
                isOnGround2 = false;
                fallStartY = y;
                if (isRobot && !releasedSinceJump) event(14);
            }
            goto done;
        }

        // Falling / on the ground.
        if (isOnGround) fallStartY = y;
        if (playerIsFallingBugged() &&
            (!isPlatformer || totalTime - lastLandTime >= 0.05000000447034836 || !canJump))
            isOnGround = false;
        {
            const int s = isUpsideDown ? -1 : 1;
            setYVelocity(yVelocity - (float)((float)((float)s * (float)(dt * grav)) * modeMul), 0);
        }
        // Terminal velocity 15, then rounded to 3 decimals (written directly, not via setYVelocity).
        double v = isUpsideDown ? std::fmin(yVelocity, 15.0) : std::fmax(yVelocity, -15.0);
        const double whole = (double)(int)v;
        if (v != whole) v = std::round((v - whole) * 1000.0) / 1000.0 + whole;
        yVelocity = v;
        // Lines 654-682: started falling (off an edge): start the spin.
        {
            const bool falling = isUpsideDown ? !(v <= 0.25) : !(v >= -0.25);
            if (falling && !isBall && !isSpider && !isRobot && !isRotating && !isOnSlope && !flag1624 &&
                (!isPlatformer || !isOnGround2) && !isLocked && !isDashing) {
                isRotating = false; flag1640 = false; rotateSpeed = 0.f;
                runNormalRotation(false, 1.0f);
            }
        }
        if (playerIsFallingBugged()) {
            const bool fast = isUpsideDown ? (yVelocity > 4.0) : (yVelocity < -4.0);
            if (fast) isOnGround2 = false;
        }
    }

done:                                                                     // LABEL_288
    wasJumpBuffered = jumpBuffered;
    wasRobotJump = releasedSinceJump;
}

// ============================================================================
// PlayerObject::pushButton  0x140397F40
// ============================================================================
bool SimPlayer::pushButton(Button b) {
    // m_holdingButtons map (+3000) bookkeeping skipped: only read by replay/UI code so far.
    if (isLocked || controlsDisabled) return false;
    if (b == Button::Jump) {
        jumpBuffered = true;
        stateRingJump = true;
        stateJumpBuffered = jumpBuffered;
        stateRingJump2 = stateRingJump;
        touchedRing = touchedCustomRing = touchedGravityPortal = maybeTouchedBreakableBlock = false;
        ringsUsedThisClick.clear();                                // +2120
        if (!touchingRings.empty()) {
            // An orb with +1856 set is used alone; otherwise custom orbs (36) first, then the rest.
            std::vector<SimObject*> rings = touchingRings, custom, other;
            for (SimObject* r : rings) {
                if (!r) break;
                if (r->exclusiveRing1856) { ringJump(r, false); jumpBuffered = false; return true; }
                (r->type == ObjType::CustomRing ? custom : other).push_back(r);
            }
            for (SimObject* r : custom) ringJump(r, false);
            for (SimObject* r : other) ringJump(r, false);
        } else {
            const bool groundMode = isBall || (!isShip && !isBird && !isDart && !isSwing && jumpBuffered);
            if (groundMode && isOnGround) updateJump(0.0f);   // instant jump on the click step
        }
    } else if ((int)b - 2 <= 1) {
        switchedDirTo(b);
    }
    return true;
}

// ============================================================================
// PlayerObject::releaseButton  0x1403981D0
// ============================================================================
bool SimPlayer::releaseButton(Button b) {
    if ((int)b == 5) {                           // both directions
        releaseButton(Button::Left);
        releaseButton(Button::Right);
        return !controlsDisabled;
    }
    if (controlsDisabled) return false;
    if (b == Button::Left) {
        holdingLeft = false;
        if (platformerXVelocity < 0.0) isMoving = false;
        return true;
    }
    if (b == Button::Right) {
        holdingRight = false;
        if (platformerXVelocity > 0.0) isMoving = false;
        return true;
    }
    if (b != Button::Jump) return true;
    jumpBuffered = false;
    stateRingJump = false;
    releasedSinceJump = true;
    if (isDashing) stopDashing();
    return true;
}

// ============================================================================
// PlayerObject::hitGround  0x14039BF30  (landing). Particles/streak/sprite parts skipped.
// ============================================================================
void SimPlayer::hitGround(bool hasObject, int objectMaterial, bool notFlipped) {
    groundMaterial = hasObject ? objectMaterial : 0;     // object +1022 (short)
    const double v = yVelocity;
    const int s = isUpsideDown ? -1 : 1;
    const bool bounced = (double)s * v > 5.0;            // v11: landing while still moving away
    isOnIce = false;
    // Landing events by fall speed (5/4/3/2/1 at 14/8/4/1) and by fall height (65-68) skipped:
    // they only matter for event triggers. TODO when event triggers are ported.
    if (!isDart) fallStartY = 0.f;                       // the wave skips that whole block
    yVelocity = 0.0;
    isSliding = false;
    isOnGround2 = true;
    groundedNoJump = !notFlipped;
    if (!bounced) {
        lastLandTime = totalTime;
        isOnGround = true;
    }
    stateOnGround = 2;
    if (!isBall) {
        if (isRotating || wasOnSlope) { isRotating = false; rotateSpeed = 0.f; }
    }
    lastGroundedX = x; lastGroundedY = y;
}

// ============================================================================
// PlayerObject::setYVelocity  0x140388D10: every velocity write is rounded to 3 decimals.
// ============================================================================
void SimPlayer::setYVelocity(double v, int) {
    const double whole = (double)(int)v;
    yVelocity = (v == whole) ? v : std::round((v - whole) * 1000.0) / 1000.0 + whole;
}

// ============================================================================
// PlayerObject::playerIsFallingBugged  0x14039A430
// "Falling" means yVelocity is below 2x gravity (above, when upside down). The normal-mode
// branch keeps an old quirk: the upside-down test uses the double, the normal one a float.
// ============================================================================
bool SimPlayer::playerIsFallingBugged() {
    if (isSideways || isPlatformer || isSwing || fixGravityBug) {
        const double v = yVelocity;
        const float g2 = gravity + gravity;
        return isUpsideDown ? v > (double)(float)-g2 : (double)g2 > v;
    }
    const double g = gravity;
    float gf = (float)g;
    if (flag2713) gf = (float)-g;
    const double v = yVelocity;
    return isUpsideDown ? v > g + g : (double)(float)(gf + gf) > v;
}

// ============================================================================
// PlayerObject::updateCollide  0x140393FF0
// Records the contact edge for this step (used by postCollision's squeeze check).
// ============================================================================
void SimPlayer::updateCollide(CollideDir dir, int objectId) {
    const float half = playerRectH() * 0.5f;
    if (dir == CollideDir::Left)  { updateCollideLeft(x, objectId);  return; }  // TODO x arg is lost in pseudocode
    if (dir == CollideDir::Right) { updateCollideRight(x, objectId); return; }
    const int s = isUpsideDown ? -1 : 1;
    if (dir == CollideDir::Bottom) {
        const double feet = y - (float)((float)s * half);
        double v = feet;
        if (collidedBottomMaxY != 0.0)
            v = isUpsideDown ? std::fmin(collidedBottomMaxY, v) : std::fmax(collidedBottomMaxY, v);
        collidedBottomMaxY = v;
        if (objectId != 0 && objectId != lastCollisionBottom) {
            lastCollisionBottom = objectId;
            collisionLogBottom.insert(objectId);
        }
    } else {                                                   // Top
        const double head = (float)((float)s * half) + y;
        double v = head;
        if (collidedTopMinY != 0.0)
            v = isUpsideDown ? std::fmax(collidedTopMinY, v) : std::fmin(collidedTopMinY, v);
        collidedTopMinY = v;
        if (objectId != 0 && objectId != lastCollisionTop) {
            lastCollisionTop = objectId;
            collisionLogTop.insert(objectId);
        }
    }
}

float SimPlayer::playerRectH() const { return rect().h; }
void SimPlayer::updateCollideLeft(float, int) {}                // 0x140394200 TODO (platformer walls)
void SimPlayer::updateCollideRight(float, int) {}               // 0x1403942A0 TODO

// ============================================================================
// PlayerObject::flipGravity  0x14039A1D0 (visual parts skipped)
// ============================================================================
void SimPlayer::flipGravity(bool flip, bool /*noEffects*/) {
    if (isUpsideDown == flip) return;
    isUpsideDown = flip;
    event(flip ? 10 : 11);
    lastFlipTime = totalTime;
    collidedBottomMaxY = 0.0;
    collidedTopMinY = 0.0;
    groundedNoJump = false;
    if (wasOnSlope || isOnSlope) flag1676 = !flag1676;
    collisionLogTop.clear(); collisionLogBottom.clear(); collisionLogLeft.clear(); collisionLogRight.clear();
    prevCollisionA = prevCollisionB = -1;                    // +1504/+1508
    lastCollisionBottom = lastCollisionTop = -1;             // +1488/+1492
    lastCollisionLeft = lastCollisionRight = -1;             // +1496/+1500
    if (!flag2017) yVelocity = yVelocity * 0.5;              // direct write, no rounding
    lastGroundedX = lastPortalX; lastGroundedY = lastPortalY;
    isOnGround = false;
}

// ============================================================================
// PlayerObject::toggleFlyMode  0x14039A4F0 (ship). Sprite/particle work skipped.
// ============================================================================
void SimPlayer::toggleFlyMode(bool enable, bool /*noEffects*/) {
    if (isShip == enable) return;
    // (exit: resetPlayerIcon, see below)
    gameModeChangedTime = totalTime;
    isShip = enable;
    if (enable) switchedToMode(5);
    isRotating = false; rotateSpeed = 0.f;
    yVelocity = yVelocity * 0.5;                     // direct write
    isOnGround2 = false;
    isOnGround = false;
    if (!isShip) resetPlayerIcon();                  // sub_14039B2E0 on exit
}

// PlayerObject::hitGroundNoJump  0x14039BED0: land without changing the on-ground state.
void SimPlayer::hitGroundNoJump(bool notFlipped) {
    const bool g = isOnGround, g2 = isOnGround2;
    const double land = lastLandTime;
    hitGround(false, 0, notFlipped);
    lastLandTime = land; isOnGround2 = g2; isOnGround = g;
}

// ---- not ported yet (waiting on pseudocode) ----------------------------------
// PlayerObject::didHitHead  0x140393C30: the "flip gravity on head hit" block state (+2944).
void SimPlayer::didHitHead() {
    if (stateFlipGravity <= 0) return;
    flipGravity(!isUpsideDown, true);
    setYVelocity(isUpsideDown ? 2.0 : -2.0, 0);                    // read after the flip
    isRising = true;                                               // +2588
    isOnGround2 = false;                                           // +2572
    if (stateNoAutoJump > 0) { isOnGround = false; jumpBuffered = false; stateRingJump = false; }
}
// PlayerObject::checkSnapJumpToObject  0x140393CB0: landing on a block exactly one
// standard jump away from the last one snaps x to the same offset (keeps jumps in sync).
void SimPlayer::checkSnapJumpToObject(SimObject* o) {
    if (!o) return;
    SimObject* prev = world ? world->findObject(lastSnapObjId) : nullptr;   // +2184
    if (prev && prev->uniqueId != o->uniqueId && prev->type == ObjType::Solid) {
        const float px = prev->x, py = prev->y, nx = o->x, ny = o->y;      // vtable +1192
        float a = 120.f, b = 90.f, c = 150.f, tol = 1.f;                    // v6 / v7 / v8 / v9
        const float sp = playerSpeed;
        bool miniCut = false;
        if (sp == 0.9f) miniCut = vehicleSize != 1.0f;
        else if (sp == 0.7f) { b = 60.f; c = 120.f; miniCut = true; }
        else if (sp == 1.1f) { a = 150.f; b = 120.f; c = 195.f; tol = 2.f; miniCut = vehicleSize != 1.0f; }
        else if (sp == 1.3f) { a = 180.f; c = 225.f; b = 135.f; tol = 2.f; miniCut = vehicleSize != 1.0f; }
        if (miniCut) a = 90.f;                                               // LABEL_14
        const int d = isUpsideDown ? -1 : 1;
        bool snap = false;
        if (tol >= std::fabs(nx - (float)(px + a)) && tol >= std::fabs(ny - (float)((float)((float)d * 30.0f) + py))) snap = true;
        else if (tol >= std::fabs(nx - (float)(px + c)) && tol >= std::fabs(ny - (float)(py - (float)((float)d * 30.0f)))) snap = true;
        else if (tol >= std::fabs(nx - (float)(px + b)) && tol >= std::fabs(ny - (float)((float)((float)d * 60.0f) + py))) snap = true;
        if (snap) {
            double tx = (double)o->x + snapOffsetX;                          // getPosition().x + +2104
            const double cur = x;
            if ((double)tol < std::fabs(tx - cur)) tx = tx <= cur ? cur - (double)tol : (double)tol + cur;
            x = (float)tx;
        }
    }
    lastSnapObjId = o->uniqueId;
    snapOffsetX = (double)(float)(x - o->x);
}
// PlayerObject::switchedToMode  0x14039BE30: turns every other mode off.
void SimPlayer::switchedToMode(int type) {
    if (type != 5)  toggleFlyMode(false, false);
    if (type != 19) toggleBirdMode(false, false);
    if (type != 16) toggleRollMode(false, false);
    if (type != 26) toggleDartMode(false, false);
    if (type != 27) toggleRobotMode(false, false);
    if (type != 33) toggleSpiderMode(false, false);
    if (type != 41) toggleSwingMode(false, false);
}
// PlayerObject::toggleBirdMode  0x14039A820 (UFO): same physics as the ship.
void SimPlayer::toggleBirdMode(bool e, bool) {
    if (isBird == e) return;
    gameModeChangedTime = totalTime;
    isBird = e;
    if (e) switchedToMode(19);
    isRotating = false; rotateSpeed = 0.f;
    yVelocity = yVelocity * 0.5;                     // direct write
    isOnGround2 = false;
    isOnGround = false;
    if (!isBird) resetPlayerIcon();                  // sub_14039B2E0 on exit
}
// PlayerObject::toggleRollMode  0x14039B570 (ball): keeps velocity and ground state.
void SimPlayer::toggleRollMode(bool e, bool) {
    if (isBall == e) return;
    gameModeChangedTime = totalTime;
    isBall = e;
    if (e) switchedToMode(16);
    isRotating = false; rotateSpeed = 0.f;
}
// PlayerObject::toggleRobotMode  0x14039B6F0: keeps velocity and ground state, boost timer full.
void SimPlayer::toggleRobotMode(bool e, bool) {
    if (isRobot == e) return;
    gameModeChangedTime = totalTime;
    isRobot = e;
    if (e) {
        switchedToMode(27);
        robotBoostTime = 1.5;
    }
    isRotating = false; rotateSpeed = 0.f;
}
// PlayerObject::toggleDartMode  0x14039AF90 (wave): ship physics, 10x10 hitbox, floor size 20.
void SimPlayer::toggleDartMode(bool e, bool) {
    if (isDart == e) return;
    gameModeChangedTime = totalTime;
    isDart = e;
    if (e) switchedToMode(26);
    isRotating = false; rotateSpeed = 0.f;
    yVelocity = yVelocity * 0.5;
    isOnGround2 = false;
    isOnGround = false;
    if (isDart) { playerSize = 20.0f; hitW = 10.0f; hitH = 10.0f; }
    else resetPlayerIcon();
}
// PlayerObject::toggleSpiderMode  0x14039BA70: 27x27 hitbox, keeps velocity and ground state.
void SimPlayer::toggleSpiderMode(bool e, bool) {
    if (isSpider == e) return;
    gameModeChangedTime = totalTime;
    isSpider = e;
    if (e) {
        switchedToMode(33);
        playerSize = 27.0f; hitW = 27.0f; hitH = 27.0f;
        robotBoostTime = 1.5;
        isRotating = false; rotateSpeed = 0.f;
    } else {
        resetPlayerIcon();
        isRotating = false; rotateSpeed = 0.f;
    }
}
// PlayerObject::toggleSwingMode  0x14039AB20: same physics as the ship.
void SimPlayer::toggleSwingMode(bool e, bool) {
    if (isSwing == e) return;
    gameModeChangedTime = totalTime;
    isSwing = e;
    if (e) switchedToMode(41);
    isRotating = false; rotateSpeed = 0.f;
    yVelocity = yVelocity * 0.5;
    isOnGround2 = false;
    isOnGround = false;
    if (!isSwing) resetPlayerIcon();
}
// PlayerObject::togglePlayerScale  0x1403A0700 (mini portal): 0.6 size, hitbox multipliers follow.
void SimPlayer::togglePlayerScale(bool mini, bool noEffects) {
    if (vehicleSize == 1.0f && !mini) return;
    if (mini) {
        if (vehicleSize != 1.0f) return;
        vehicleSize = 0.6f;
    } else {
        if (isPlatformer) stateScale = 2;
        vehicleSize = 1.0f;
    }
    rectMulW = vehicleSize;
    rectMulH = vehicleSize;
    // The burst effect calls rand() once (it moves the RNG used by random triggers).
    if (playEffects2020 && !flag2017 && !layerFlag12837 && !noEffects) callRand();
    if (isBall && isRotating && !isLocked && !isDashing) { isRotating = false; rotateSpeed = 0.f; }
}
// PlayerObject::resetPlayerIcon  0x14039B2E0 (batch 12): +764 = +768 = +2736 = 30.0f
// (1106247680 = 0x41F00000). Everything else in it is the icon, particles and trail.
// sub_14038D060 at the start, and (when not dashing) +1832/+1640/+1824 = 0 plus
// sub_14038D220(0) / sub_14038D350 (ball) look like icon-frame resets: not ported.
void SimPlayer::resetPlayerIcon() { playerSize = 30.0f; hitW = 30.0f; hitH = 30.0f; }
void SimPlayer::incrementJumps() {}                              // 0x14038CBA0 (stats only?) TODO
void SimPlayer::spiderTestJump(bool) {}                          // 0x140394340 TODO
bool SimPlayer::switchedDirTo(Button) { return true; }           // 0x140397E30 TODO
void SimPlayer::updateMove(float) {}
// PlayerObject::stopDashing  0x140396650 (physics parts; the rest is the dash sprite).
void SimPlayer::stopDashing() {
    if (!isDashing) return;
    isDashing = false;
    lastLandTime = 0.0;                                            // +2576
    if (isPlatformer) {
        if (SimObject* ring = world ? world->findObject(dashRingId) : nullptr) {
            const float k = ring->dashSpeed1868;
            const float vy = (float)(k * dashY), vx = (float)(k * dashX);
            boostActive = true;                                    // +2386
            yVelocity = vy;                                        // direct write
            platformerXVelocity = vx;
            affectedByForces = true;                               // +2964
            if (ring->dashFlag1877) { boostActive = false; affectedByForces = false; }
        }
    }
    dashRingId = 0;                                                // +1424
    // platformer cube rotation speed (+1824/+1832) and ball/robot/spider visuals: not physics
    event(24);
}

} // namespace pf

namespace pf {
OBB2D SimPlayer::orientedBox() const {
    OBB2D b;
    const float w = (float)((float)(rectMulW * hitW) * hitMulW);   // +916 * +764 * +1160
    const float h = (float)((float)(rectMulH * hitH) * hitMulH);   // +920 * +768 * +1164
    b.calculateWithCenter(x, y, w, h, -rotation * 0.017453292f);
    return b;
}
} // namespace pf
