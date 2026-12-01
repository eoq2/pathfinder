// Rotation.cpp - the cube's spin. It matters for physics because the player's rotated hitbox
// (used against rotated objects) turns with it. Ported from the full assembly (GeometryDash_exe.asm):
//   PlayerObject::runNormalRotation        0x14038D220 (every caller passes speed 1.0)
//   PlayerObject::convertToClosestRotation 0x14038D100
//   PlayerObject::updateRotation(dt)       0x140391020
//   PlayerObject::updateRotation(dt, rot)  0x140391260
//   slerpAngle                             0x140071EF0
// Constants: 0.5, 1.0, 60.0, 0.017453292 (deg->rad), 57.29578 (rad->deg), 0.175, 3.0,
// 57.29577951308232, 80.0, +-0.25.
// Ship / UFO / wave / swing (updateShipRotation 0x140390C40) are not ported yet.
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

// sub_140071EF0: eases between two angles (radians) by t, the shortest way round.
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

// updateRotation(dt, rotation) 0x140391260: ease towards targetDeg.
void SimPlayer::rotateTowards(float dt, float targetDeg) {
    if (isDashing) return;
    const float targetRad = targetDeg * 0.017453292f;
    const float curRad = rotation * 0.017453292f;
    float f = playerSpeed * 0.175f;
    if (isShip) f = f * 0.5f;
    else if (!isBird && !isDart && !isSwing && !isBall && isOnGround2 && !isOnSlope && !wasOnSlope)
        f = f * 3.0f;                                            // settling on the ground: 3x faster
    f = f * dt;
    const float t = dt < f ? dt : f;                             // minss
    float r = slerpAngle(curRad, targetRad, t) * 57.29578f;
    if (isPlatformer && (isShip || isBird || isDart || isSwing) && isOnSlope && reverseRelated > 0) r = targetDeg;
    rotation = r;                                                // setRotation (vtable +336)
}

// updateRotation(dt) 0x140391020, dt in 60ths of a second (0.25 per step at 240 TPS).
void SimPlayer::updateRotation(float dt) {
    if (isLocked || isDashing) return;
    if (!isBall) {
        if (isOnSlope) {
            float r = convertToClosestRotation((float)(slopeRotation * 57.29577951308232));
            if (isPlatformer && platformerSpeed2912 > 80.0 && (platformerMovingLeft || platformerMovingRight)) r = 0.0f;
            rotateTowards(dt, r);
        } else if (isShip || isBird || isDart || isSwing) {
            // updateShipRotation 0x140390C40  TODO (other modes)
        } else {
            const bool falling = isUpsideDown ? yVelocity > 0.25 : -0.25 > yVelocity;
            if (!isOnGround2 || falling || wasOnSlope) {
                if ((isRobot || isSpider) && !wasOnSlope) rotateTowards(dt * 0.5f, 0.0f);
            } else if (!isPlatformer || !isRotating) {
                isRotating = false; flag1640 = false; rotateSpeed = 0.f;   // WORD +1832, +1640, +1824
                rotateTowards(dt, convertToClosestRotation(0.0f));
            }
        }
    }
    if (rotateSpeed != 0.0f) {
        float k = 1.0f;
        if (flag1640 && isBall) k = spinMul1828;
        rotation = rotation + (float)((float)((float)(dt / 60.0f) * rotateSpeed) * k);
    }
}

} // namespace pf
