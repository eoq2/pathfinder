// Rotation.cpp - the cube's spin (batch 18). It matters for physics because the player's
// rotated hitbox (used against rotated objects) turns with it.
//   PlayerObject::runNormalRotation        0x14038D220
//   PlayerObject::convertToClosestRotation 0x14038D100
//   PlayerObject::updateRotation(dt)       0x140391020
//   PlayerObject::updateRotation(dt, rot)  0x140391260
// Pseudocode: docs/re/pseudo/batch18.txt. Guesses (numbers the pseudocode hides), to confirm
// with the asm of 0x140391020 / 0x140391260 and the pseudocode of 0x140071EF0:
//   - the spin step is rotation += rotateSpeed * dt (dt in seconds);
//   - the speed passed to runNormalRotation is 1.0;
//   - convertToClosestRotation starts from 0 (so it returns the nearest multiple of 90);
//   - updateRotation(dt, target) jumps straight to the target (it eases with slerpAngle
//     0x140071EF0, ported below, but with arguments the pseudocode hides).
// Ship / UFO / wave / swing (updateShipRotation 0x140390C40) and ball rotation are not ported.
#include "World.hpp"
#include <cmath>

namespace pf {

void SimPlayer::runNormalRotation(bool force, float speed) {
    const bool cubeLike = !isShip && !isBird && !isDart && !isSwing && !isRobot && !isSpider && !isDashing &&
                          (!isPlatformer || holdingLeft || holdingRight || platformerMovingLeft || platformerMovingRight);
    if (!force && !cubeLike) return;
    const float t = vehicleSize == 1.0f ? 0.43333334f : 0.33333334f;   // seconds per half turn
    isRotating = true;                                                 // +1832
    const int half = isUpsideDown ? -180 : 180;
    const int dir = isGoingLeft ? -1 : 1;
    const int side = isSideways ? -1 : 1;
    rotateSpeed = (float)((float)((float)((float)(dir * half) * (float)side) * gravityMod) * speed) / t;   // +1824
}

float SimPlayer::convertToClosestRotation(float start) {
    if (isShip || isBird || isDart || isSwing || isRobot || isSpider || isDashing) return start;
    float v2 = start, v4 = start;
    const float cur = (float)((int)rotation % 360);
    if (v2 <= cur) {
        for (; cur > v2; v2 = v2 + 90.0f) v4 = v2;
    } else {
        do { v4 = v2; v2 = v2 + -90.0f; } while (v2 > cur);
    }
    return std::fabs(cur - v4) > std::fabs(cur - v2) ? v2 : v4;
}

// sub_140071EF0: eases between two angles (radians) by t, the shortest way round
// (a quaternion-style slerp of the half angles). Exact; how updateRotation calls it is not
// known yet (its arguments are hidden), so rotateTowards still snaps.
float slerpAngle(float a1, float a2, float a3) {
    const float v3 = a1 * 0.5f;
    const float v6 = std::cos(a1 * 0.5f);
    const float v7 = a2 * 0.5f;
    const float v8 = std::sin(v3);
    float v9 = std::cos(v7);
    float v10 = std::sin(v7);
    float v11 = (float)(v10 * v8) + (float)(v9 * v6);
    if (v11 < 0.0f) { v11 = -v11; v10 = -v10; v9 = -v9; }
    float v12 = (float)(1.0 - (double)a3);
    if ((float)(1.0 - (double)v11) > 0.0001f) {
        const float v13 = std::acos(v11);
        const float v14 = std::sin(v13);
        v12 = std::sin(v12 * v13) / v14;
        a3 = std::sin(v13 * a3) / v14;
    }
    const double v15 = std::atan2((double)(float)((float)(v8 * v12) + (float)(a3 * v10)),
                                  (double)(float)((float)(v6 * v12) + (float)(a3 * v9)));
    return (float)(v15 + v15);
}

void SimPlayer::rotateTowards(float /*dtSec*/, float target) {
    if (isDashing) return;
    rotation = target;                                                 // GUESS (sub_140071EF0)
}

void SimPlayer::updateRotation(float dtSec) {
    if (isLocked || isDashing) return;
    if (!isBall) {
        const bool vehicle = isShip || isBird || isDart || isSwing;
        const bool falling = isUpsideDown ? yVelocity > 0.25 : yVelocity < -0.25;
        if (isOnSlope) {
            rotateTowards(dtSec, convertToClosestRotation(0.f));
        } else if (vehicle) {
            // updateShipRotation 0x140390C40  TODO (other modes)
        } else if (!isOnGround2 || falling || wasOnSlope) {
            if ((isRobot || isSpider) && !wasOnSlope) rotateTowards(dtSec, convertToClosestRotation(0.f));
        } else if (!isPlatformer || !isRotating) {
            // On the ground: stop spinning and settle on the nearest quarter turn.
            isRotating = false; flag1640 = false; rotateSpeed = 0.f;
            rotateTowards(dtSec, convertToClosestRotation(0.f));
        }
    }
    if (rotateSpeed != 0.0f) rotation = rotation + rotateSpeed * dtSec;   // GUESS (hidden math)
}

} // namespace pf
