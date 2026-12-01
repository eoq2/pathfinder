// Step.cpp - one physics step, in the order of GJBaseGameLayer::update (0x140237850, lines 328-786).
// Only what the simulator has so far: triggers, camera and effects are not stepped yet.
#include "World.hpp"

namespace pf {

static void applyInput(SimPlayer& p, Input in) {
    if (in == Input::Press) p.pushButton(Button::Jump);
    else if (in == Input::Release) p.releaseButton(Button::Jump);
}

static void resetStepLogs(SimPlayer& p) {
    // lines 403-410
    p.collisionLogTop.clear(); p.collisionLogBottom.clear();
    p.collisionLogLeft.clear(); p.collisionLogRight.clear();
    p.prevCollisionA = p.lastCollisionBottom;
    p.prevCollisionB = p.lastCollisionTop;
    p.lastCollisionBottom = p.lastCollisionTop = -1;
    p.lastCollisionLeft = p.lastCollisionRight = -1;
}

void World::step(Input p1Input, Input p2Input) {
    const double dtSec = 1.0 / (double)tps;          // v27 (min(timeWarp,1) = 1 for now)
    const float dt60 = (float)(dtSec * 60.0);         // v26: 0.25 at 240 TPS

    levelTime = forcedLevelTime >= 0.0 ? forcedLevelTime : dtSec + levelTime;   // line 337
    forcedLevelTime = -1.0;
    p1.totalTime = levelTime;                         // lines 354-355
    p2.totalTime = levelTime;
    stepCounter += 2;                                 // processCommands: +992 += 2 (full step)

    // Speed portal touched last step (lines 387-395): updateTimeMod on the players.
    if (pendingSpeed != 0.0f) {
        const float speed = pendingSpeed; const bool nofx = pendingSpeedNoEffects;
        pendingSpeed = 0.0f; pendingSpeedNoEffects = false;
        p1.updateTimeMod(speed, nofx);
        if (isDual) p2.updateTimeMod(speed, nofx);
    }

    // processCommands -> processQueuedButtons: inputs for this step  (line 398)
    applyInput(p1, p1Input);
    for (Input in : queuedP1) applyInput(p1, in);
    if (isDual) {
        applyInput(p2, p2Input);
        for (Input in : queuedP2) applyInput(p2, in);
    }
    queuedP1.clear(); queuedP2.clear();

    p1.resetTouchedRings(false);                      // line 399
    if (isDual) p2.resetTouchedRings(false);
    resetStepLogs(p1);
    resetStepLogs(p2);

    // TODO triggers: updateTimers, prepareMoveActions, processMoveActionsStep, postMoveActions,
    // updateCollisionBlocks (lines 463-469). Until then objects never move:
    for (SimObject& o : objects) { o.lastX = o.x; o.lastY = o.y; }

    const bool ignoreDamage = flag12444;              // || +2182  TODO
    p1.update(dt60);                                  // line 478
    if (!p1.isLocked) checkCollisions(p1, dt60, ignoreDamage);
    if (isDual) {
        p2.update(dt60);
        if (!p2.isLocked) checkCollisions(p2, dt60, ignoreDamage);
    }
    // checkSpawnObjects (triggers)  TODO
    // Lines 531-545: the spin (the player's rotated hitbox turns with it), then +2552 = position.
    p1.prevRotation = p1.rotation;
    p2.prevRotation = p2.rotation;
    p1.updateRotation(dt60);                          // the game passes the step's dt in 60ths
    if (isDual) p2.updateRotation(dt60);
    p1.prevPosX = p1.x; p1.prevPosY = p1.y;
    if (isDual) { p2.prevPosX = p2.x; p2.prevPosY = p2.y; }
    prevMaxPortalY = getMaxPortalY();                 // line 594-595 (+1892)
}

} // namespace pf
