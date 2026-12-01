// Verify.hpp - "verify mode": the simulator runs beside the real game and the mod logs the
// first step where the two disagree. This is what v0.2.5 is tested with.
#pragma once

class PlayLayer;
class PlayerObject;

namespace pfmod {

// After PlayLayer::resetLevel: load the level and both players into a fresh simulator world.
void verifyStart(PlayLayer* pl);
// From the pushButton / releaseButton hooks (button 1 = jump). Applied in the next sim step.
void verifyInput(PlayerObject* p, int button, bool press);
// After GJBaseGameLayer::checkCollisions(p) returned for a player: step / compare.
void verifyAfterCollisions(PlayerObject* p, float dt);

} // namespace pfmod
