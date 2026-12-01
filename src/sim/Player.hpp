// Player.hpp - our own copy of the physics state of a GD PlayerObject (2.2081, Windows).
//
// Every field notes the byte offset it lives at inside the real PlayerObject, and the
// name Geode's bindings give it. Keep the types EXACTLY as GD has them (float vs double):
// GD mixes both, and changing one changes the rounding, which makes our sim drift.
#pragma once
#include <cstdint>
#include <set>
#include <vector>
#include "ObjPhysics.hpp"

namespace pf {

struct World;

enum class Button : int { Jump = 1, Left = 2, Right = 3 };  // PlayerButton
enum class CollideDir : int { Top = 0, Bottom = 1, Left = 2, Right = 3 };  // PlayerCollisionDirection

struct SimPlayer {
    // ---- position ---------------------------------------------------------
    float x = 0.f, y = 0.f;              // +2704 m_position (cocos2d::CCPoint, float)
    float lastX = 0.f, lastY = 0.f;      // +1232 GameObject last position, set at start of update()
    float prevPosX = 0.f, prevPosY = 0.f;// +2552 m_shipRotation (re-used: position before updateRotation)
    float yDeltaThisTick = 0.f;          // +2740 m_yVelocityRelated3 (dy applied this tick)

    // ---- velocity / speed -------------------------------------------------
    double yVelocity = 0.0;              // +2464 m_yVelocity, clamped to [-1000, 1000]
    double platformerXVelocity = 0.0;    // +2808 m_platformerXVelocity, clamped to [-1000, 1000]
    float  playerSpeed = 0.9f;           // +2548 m_playerSpeed (speed portal value)
    double speedMultiplier = 5.7700018882751465; // +1976 m_speedMultiplier (live value)
    float  vehicleSize = 1.f;            // +2544 m_vehicleSize (1 = normal, other = mini)

    // Pending horizontal shift, spread over ticks (max 2% of a tick's x move per tick).
    double pendingX = 0.0;               // +2512 m_maybeReverseSpeed
    double extraX = 0.0;                 // +2520 m_maybeReverseAcceleration

    // ---- game mode flags (+2489..+2500, in this order) ---------------------
    bool isShip = false;                 // +2489
    bool isBird = false;                 // +2490 (UFO)
    bool isBall = false;                 // +2491
    bool isDart = false;                 // +2492 (wave)
    bool isRobot = false;                // +2493
    bool isSpider = false;               // +2494
    bool isUpsideDown = false;           // +2495 (gravity flipped)
    bool isDead = false;                 // +2496
    bool isOnGround = false;             // +2497
    bool isGoingLeft = false;            // +2498
    bool isSideways = false;             // +2499 (rotated gameplay: x and y swapped)
    bool isSwing = false;                // +2500
    bool isOnGround2 = false;            // +2572
    bool isLocked = false;               // +2602 (no movement this tick)
    bool isPlatformer = false;           // +2928

    // ---- dash orb ---------------------------------------------------------
    bool   isDashing = false;            // +2532
    double dashX = 0.0;                  // +1392 m_dashX
    double dashY = 0.0;                  // +1400 m_dashY
    double dashStartTime = 0.0;          // +1416 m_dashStartTime
    float  dashRingDuration = 0.f;       // dash ring object +1872 (0 = until released)

    // ---- input ------------------------------------------------------------
    bool jumpBuffered = false;           // +2437 m_jumpBuffered (acts as "holding" for wave)
    bool stateRingJump = false;          // +2438
    bool stateJumpBuffered = false;      // +2441 copy of jumpBuffered at end of tick
    bool stateRingJump2 = false;         // +2442 copy of stateRingJump at end of tick
    bool touchedRing = false;            // +2443 \  these four are cleared together
    bool touchedCustomRing = false;      // +2444  | at the end of every update()
    bool touchedGravityPortal = false;   // +2445  |
    bool maybeTouchedBreakableBlock = false; // +2446 /

    // ---- per-tick countdown states (decremented once per update()) ----------
    int stateOnGround = 0;               // +2780
    int stateBoostX = 0;                 // +2788 \  decremented together with one SSE subtract
    int stateBoostY = 0;                 // +2792  | (xmmword_140623F50, assumed {1,1,1,1})
    int maybeStateForce2 = 0;            // +2796  |
    int stateScale = 0;                  // +2800 /
    int stateNoAutoJump = 0;             // +2932
    int stateDartSlide = 0;              // +2936
    int stateHitHead = 0;                // +2940
    int stateFlipGravity = 0;            // +2944
    float gravityMod = 1.f;              // +2948
    int stateForce = 0;                  // +2952 ticks of force left
    float forceX = 0.f, forceY = 0.f;    // +2956 m_stateForceVector, reset to 0 every tick
    bool affectedByForces = false;       // +2964

    // ---- jump / gravity (from updateJump) ------------------------------------
    double jumpVelocity = 11.180031776428223; // +1984 (bindings: m_yStart) jump strength (live value)
    double gravity = 0.9581990242004395; // +1992 m_gravity (live value, = 0.958199f)
    bool wasJumpBuffered = false;        // +2439 jumpBuffered at end of last updateJump
    bool wasRobotJump = false;           // +2440 copy of releasedSinceJump
    bool releasedSinceJump = false;      // +2460 (bindings: m_touchedPad) set by releaseButton
    bool isRising = false;               // +2588 (bindings: m_maybeIsBoosted) true while going up after a jump
    double robotBoostTime = 0.0;         // +2096 robot hold-jump timer (max 1.5)
    bool boostActive = false;            // +2386 velocity was pushed by a force/pad: skip ship/ufo clamps
    double lastLandTime = 0.0;           // +2576 m_lastLandTime
    double slopeStartTime = 0.0;         // +1432 m_slopeStartTime
    float fallStartY = 0.f;              // +3132 y where the current fall started
    bool controlsDisabled = false;       // +2603 m_controlsDisabled
    bool groundedNoJump = false;         // +2601 set by hitGround (= !notFlipped arg)
    float lastGroundedX = 0.f, lastGroundedY = 0.f; // +2604 m_lastGroundedPos
    int groundMaterial = 0;              // +2540 m_groundObjectMaterial
    bool isOnIce = false;                // +2856 m_isOnIce
    bool isSliding = false;              // +2841 m_isSliding

    // ---- slopes ---------------------------------------------------------------
    bool isOnSlope = false;              // +2480
    bool wasOnSlope = false;             // +2481
    float slopeVelocity = 0.f;           // +2484
    bool maybeUpsideDownSlope = false;   // +2488
    float slopeAngleRadians = 0.f;       // +1688
    double slopeRotation = 0.0;          // +2352 m_slopeRotation (radians, signed)
    double slopeSpeed2360 = 0.0;         // +2360 slope rise per step (h / (w / speed))
    double slopeSnapY = 0.0;             // +2368 last snap y on a slope
    double slopeSnapY2 = 0.0;            // +2376 (sideways version)
    int lastSlopeUid = 0;                // +1672
    int currentSlopeId = 0;              // +1656 slope we are on
    int preSlopeId = 0;                  // +1648
    int slopeObjectId = 0;               // +1512 slope we landed on (moving-slope checks)
    float slopeAngle1528 = 0.f;          // +1528
    bool slopeCeiling2387 = false;       // +2387 the slope we are on is ceiling-type
    bool slopeClampLow2384 = false;      // +2384
    bool slopeClampTop2385 = false;      // +2385
    bool flag1641 = false;               // +1641
    double slopeStartYVel = 0.0;         // +1384
    double lastSlopeLeaveTime = 0.0;     // +2896
    std::vector<int> slopeContacts;      // +1760 map (uid -> object), insertion order
    bool currentSlopeFlag1305 = false;   // current slope object (+1656) byte +1305

    // ---- platformer -------------------------------------------------------------
    bool holdingRight = false;           // +2816
    bool holdingLeft = false;            // +2817
    bool leftPressedFirst = false;       // +2818
    bool isMoving = false;               // +2904
    bool platformerMovingLeft = false;   // +2905 (wall-slide side flags)
    bool platformerMovingRight = false;  // +2906
    bool isSlidingRight = false;         // +2907
    int wallJumpCount = 0;               // +2876 (bindings: m_maybeSlidingTime)
    double wallJumpTime = 0.0;           // +2880
    bool flag1532 = false;               // +1532 (unknown, used with wall jumps)

    // ---- rotation (visual for the cube, but a few physics checks read it) -------
    float rotateSpeed = 0.f;             // +1824
    bool isRotating = false;             // +1832
    bool flag1624 = false;               // +1624 (standing on a moving object)

    // ---- collision bookkeeping (reset every step) -----------------------------
    float playerSize = 30.f;             // +2736 floor-height size (live: cube 30, wave 20)
    float hitW = 30.f, hitH = 30.f;      // +764 / +768 hitbox size (live: cube 30, wave 10)
    float hitMulW = 1.f, hitMulH = 1.f;  // +1160 / +1164 (live: 1)
    bool wasTeleported = false;          // +1376 m_wasTeleported
    bool fixGravityBug = false;          // +1377 m_fixGravityBug
    bool flag2713 = false;               // +2713 = the level's dual flag (toggleDualMode sets it on both players;
                                         //         flips the gravity sign in playerIsFallingBugged)
    bool flag2728 = false;               // +2728 set on player 2 while a dual portal runs toggleDualMode
    bool isOnGround4 = false;            // +2872 isOnGround2 at the start of checkCollisions
    bool outOfBoundsLastStep = false;    // +3128: bounds death needs two steps in a row
    double lastFlipTime = 0.0;           // +2048 m_lastFlipTime
    double gameModeChangedTime = 0.0;    // +2008 m_gameModeChangedTime
    double collidedTopMinY = 0.0;        // +2392
    double collidedBottomMaxY = 0.0;     // +2400
    double collidedLeftMaxX = 0.0;       // +2408
    double collidedRightMinX = 0.0;      // +2416
    int lastCollisionBottom = -1;        // +1488
    int lastCollisionTop = -1;           // +1492
    int lastCollisionLeft = -1;          // +1496
    int lastCollisionRight = -1;         // +1500
    int prevCollisionA = -1, prevCollisionB = -1; // +1504/+1508 (last step's bottom/top)
    float lastPortalX = 0.f, lastPortalY = 0.f;   // +2560 m_lastPortalPos
    int lastActivatedPortal = 0;         // +2688 (object unique id here)
    bool flag1676 = false;               // +1676 toggled by flips while on a slope
    bool flag2017 = false;               // +2017 when set, flips don't halve yVelocity
    std::set<int> collisionLogTop, collisionLogBottom, collisionLogLeft, collisionLogRight; // +1456.. dicts

    // ---- block collisions (collidedWithObjectInternal) --------------------------
    World* world = nullptr;              // set by World (for deaths, breakable blocks)
    int playerIndex = 0;                 // 0 = player 1, 1 = player 2 (activation bookkeeping)
    int uniqueId = 0;                    // +924
    float rectMulW = 1.f, rectMulH = 1.f; // +916 / +920 (getObjectRect multipliers; live: 1)
    int collidedObjectId = 0;            // +1544 m_collidedObject (block we stand on; moving platforms)
    double platformVelY = 0.0;           // +1584 how fast the block under/over us moved (units per dt)
    double platformVel1592 = 0.0;        // +1592
    double slopeSnapExtra = 0.0;         // +1664 extra snap margin right after leaving a slope
    double lastSpiderFlipTime = 0.0;     // +2080
    bool padRingRelated = false;         // +2016 m_padRingRelated
    bool canRunIntoBlocks = false;       // +2021 when set, running into a block doesn't kill
    bool flag3140 = false;               // +3140
    bool hitWhileProtected = false;      // +2436 m_maybeIsColliding (block hit while canRunIntoBlocks)
    bool playEffects2020 = false;        // +2020 m_playEffects (when off, a crush puts the player back)
    int collidedObject2Id = 0;           // +1536
    double platformVelPrev1576 = 0.0, platformVel1600 = 0.0, platformVel1608 = 0.0, platformVel1616 = 0.0;
    double lastPlatformTime2592 = 0.0;   // +2592
    double platformerCarry2864 = 0.0;    // +2864
    bool flag2832 = false;               // +2832
    double fallSpeed = 0.0;              // +2472 m_fallSpeed (yVelocity at the end of last step)
    int reverseRelated = 0;              // +2504
    bool flag3136 = false, flag3142 = false; // +3136 skips the crush check; +3142 uses dt*4 as the step scale

    // ---- orbs ------------------------------------------------------------------
    std::vector<SimObject*> touchingRings; // +2616 orbs touched this step, waiting for a click
    std::set<int> touchedRingIds;        // +2624
    std::set<int> ringsUsedThisClick;    // +2120 (cleared on every jump press)
    bool ringJumped = false;             // +2112
    bool hasEverHitRing = false;         // +2697
    bool flag3141 = false;               // +3141 (custom orbs also clear stateRingJump)

    // ---- time ---------------------------------------------------------------
    double totalTime = 0.0;              // +2720 m_totalTime (= level time, set by the game loop)

    // Position history, one sample every 0.01 s (used by follow-player triggers).
    float followAccum = 0.f;             // +2776
    int   followIndex = 0;               // +2748 m_followRelated
    float followHistory[200] = {};       // +2752 m_playerFollowFloats

    // Hooks back into the world (set by World). GD calls the CRT rand() inside updateJump,
    // so the random-trigger sequence depends on it: the world owns one MSVC-compatible RNG.
    int (*rng)(void* ctx) = nullptr;
    void* rngCtx = nullptr;
    void (*gameEvent)(void* ctx, int eventId, int material) = nullptr;  // GJBaseGameLayer::gameEventTriggered
    void* eventCtx = nullptr;
    int anticheatGround = 0, anticheatRand = 0, anticheatSum = 0;      // +2456/+2452/+2448

    // ---- functions (ported from GD) -----------------------------------------
    void update(float dt);               // PlayerObject::update          0x140388D80  ported
    void updateJump(float dt);           // PlayerObject::updateJump      0x14038B900  ported
    bool pushButton(Button b);           // PlayerObject::pushButton      0x140397F40  ported (rings TODO)
    bool releaseButton(Button b);        // PlayerObject::releaseButton   0x1403981D0  ported
    void hitGround(bool hasObject, int objectMaterial, bool notFlipped); // 0x14039BF30 ported (physics part)

    void setYVelocity(double v, int type); // 0x140388D10 ported
    bool playerIsFallingBugged();        // 0x14039A430 ported
    void updateCollide(CollideDir d, int objectId); // 0x140393FF0 ported
    float playerRectH() const;           // getObjectRect().size.height  TODO exact (0x1401976C0)

    // not ported yet:
    void updateCollideLeft(float x, int objectId);  // 0x140394200
    void updateCollideRight(float x, int objectId); // 0x1403942A0
    void updateMove(float dt);           // 0x14038A0C0 (platformer)
    void stopDashing();                  // 0x140396650 ported
    void flipGravity(bool flip, bool noEffects); // 0x14039A1D0 ported
    void hitGroundNoJump(bool notFlipped);       // 0x14039BED0 ported
    void toggleFlyMode(bool enable, bool noEffects); // 0x14039A4F0 ported
    void toggleBirdMode(bool e, bool ne);   // 0x14039A820 ported
    void toggleRollMode(bool e, bool ne);   // 0x14039B570 ported
    void toggleRobotMode(bool e, bool ne);  // 0x14039B6F0 ported
    void toggleDartMode(bool e, bool ne);   // 0x14039AF90 ported (10x10 hitbox, size 20)
    void toggleSpiderMode(bool e, bool ne); // 0x14039BA70 ported (27x27)
    void toggleSwingMode(bool e, bool ne);  // 0x14039AB20 ported
    void togglePlayerScale(bool mini, bool noEffects); // 0x1403A0700 ported (0.6)
    void resetPlayerIcon();                 // 0x14039B2E0 ported (hitbox parts)
    void copyAttributes(const SimPlayer& from); // sub_1403A04A0 ported
    // GameObject::updateOrientedBox on the player: PlayerObject::getRealPosition 0x14039DC20 is the
    // node position, getObjectRotation 0x1403A0670 is the node rotation (the cube's spin!), box
    // offset 0 (dump). So rotated hazards are checked against the spinning cube.
    OBB2D orientedBox() const;
    // CCNode rotation in degrees (getRotation, vtable +344): the cube's spin. Simulated by the
    // functions below; two numbers are still guesses (see Rotation.cpp).
    float rotation = 0.f;
    float prevRotation = 0.f;            // +2568 rotation before this step's updateRotation
    bool flag1640 = false;               // +1640 (cleared whenever the spin is reset)
    void runNormalRotation(bool force, float speed);   // 0x14038D220
    float convertToClosestRotation(float start);       // 0x14038D100
    void updateRotation(float dt);                     // 0x140391020 (once per step, after collisions; dt in 60ths)
    void rotateTowards(float dt, float targetDeg);     // 0x140391260
    float spinMul1828 = 1.f;             // +1828 spin multiplier (used while +1640 is set, ball)
    double platformerSpeed2912 = 0.0;    // +2912 (platformer: above 80 on a slope the cube stays level)
    void updateTimeMod(float speed, bool noEffects); // 0x1403A0D50 ported
    bool layerFlag12837 = false;            // play layer +12837 (skips the mini burst effect)
    // 0x1403919B0 collidedWithObject -> 0x140391A70 collidedWithObjectInternal (PlayerCollide.cpp).
    // rect == nullptr means "use the object's own rect" (GD passes an all-zero CCRect for that).
    bool collidedWithObject(float dt, SimObject* o, const Rect* rect, bool skipCheck);
    bool preSlopeCollision(float dt, SimObject& o);                         // 0x14038F2E0
    void collidedWithSlopeInternal(float dt, SimObject& o, bool forced);    // 0x14038F810
    void postCollisionSlopes(bool movingLeft, bool movingRight);           // postCollision 214-363
    void postCollisionSlopeMoved(float dt);                                 // postCollision 923-966
    void didHitHead();                   // 0x140393C30 ported
    void checkSnapJumpToObject(SimObject* o); // 0x140393CB0 ported
    void switchedToMode(int type);       // 0x14039BE30 ported
    void postCollision(float dt, bool isHalfTick); // 0x14038D580 (PostCollision.cpp)
    void boostPlayer(float yVel);        // 0x14039FEE0 ported
    void ringJump(SimObject* ring, bool skipCheck); // 0x140398C00 ported (custom/teleport/dash orbs TODO)
    void bumpPad(float bumpMod, ObjType type, bool noEffects, SimObject* pad); // PlayerObject::bumpPlayer 0x14039F6A0 ported
    void propellPlayer(float yVel, bool noEffects, ObjType type); // 0x14039F850 ported
    void doReversePlayer(bool reverse);  // 0x140398510 ported
    bool reverseSync = false;            // +1378 m_reverseSync
    double dashAngle = 0.0;              // +1408 m_dashAngle
    int dashRingId = 0;                  // +1424 m_dashRing
    int lastSnapObjId = 0;               // +2184 last block landed on (snap jumps)
    double snapOffsetX = 0.0;            // +2104 player x - that block's x
    bool flag2992 = false;               // +2992
    void reversePlayer(SimObject* o);    // 0x140398430 ported
    void startDashing(SimObject* ring);  // 0x140395910 ported (angle arg of ccpForAngle assumed degrees->radians)
    void resetTouchedRings(bool removeAll); // 0x1403982E0 ported
    void incrementJumps();               // 0x14038CBA0
    void spiderTestJump(bool dynamic);   // 0x140394340
    bool switchedDirTo(Button b);        // 0x140397E30

    // Player hitbox: getObjectRect() with the player's own size and scale.
    // TODO: the two multipliers getObjectRect() passes (asm of 0x1401976A0), and width/height (+1160/+1164).
    // getObjectRect: +1160 * +764 by +1164 * +768, times +916/+920 (all from the live dump).
    Rect rect() const { return objectRect(hitMulW, hitMulH, hitW, hitH, false, false, 0.f, 0.f, x, y, rectMulW, rectMulH); }
    // Inner hitbox (vtable +1160, getObjectRect2 0x140197850): touching a block with this kills.
    // Inner box = getObjectRect(k, k), k = dword_140622AA0 = 0x3E99999A = 0.3f (confirmed, batch 13).
    Rect innerRect() const { return objectRect(hitMulW, hitMulH, hitW, hitH, false, false, 0.f, 0.f, x, y, 0.3f, 0.3f); }
    std::set<int> forceBlocksUsed;       // +2968 m_jumpPadRelated: force-block ids already applied this step
    void event(int id, int material = 0) { if (gameEvent) gameEvent(eventCtx, id, material); }

  private:
    int callRand() { return rng ? rng(rngCtx) : 0; }
};

// MSVC CRT rand(): the LCG GD's rand() calls use. One per world, so a save state copies it.
struct MsvcRand {
    uint32_t state = 1;
    int next() { state = state * 214013u + 2531011u; return (int)((state >> 16) & 0x7FFF); }
};

} // namespace pf
