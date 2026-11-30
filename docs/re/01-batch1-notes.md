# Batch 1 findings (GD 2.2081, Windows)

Raw pseudocode is in `pseudo/`. Field names come from Geode's bindings (geode-sdk/bindings, 2.2081),
matched to offsets by walking the member list; see `src/sim/Player.hpp` for the full offset map.

## The tick loop (GJBaseGameLayer::update 0x140237850)
- `getModifiedDelta` rounds each frame's time to whole steps of `min(1, timeWarp) / 240` s and carries
  the remainder (+12880). Steps per frame = `round(dt*60 / min(timeWarp,1) * 4)`, at least 1.
- Per step: `dt60 = 0.25 * min(timeWarp,1)` at 240 TPS. This `dt60` goes to checkCollisions, and
  (almost certainly, the argument is lost in the pseudocode) to `PlayerObject::update`.
- **TPS Bypass** must change both the 1/240 constant in getModifiedDelta and the `* 4.0` step-count
  factor in update (both hard-coded). Then dt60 = 60/TPS.
- **Click Between Steps** (2.2081): when on (+14233) and a queued input's timestamp lands inside a
  step, that step is split into two half steps. The pathfinder places inputs on step boundaries, so
  we can ignore this, but playback must run with it off (or inputs must be timed the same way).
- Order inside one step (physics-relevant only):
  1. level time += dt; player totalTime = level time
  2. updateSpawnTriggers, apply pending speed change (updateTimeMod)
  3. processCommands -> processQueuedButtons (inputs applied here)
  4. resetTouchedRings, clear per-step collision logs
  5. updateTimers, prepareMoveActions, processMoveActionsStep, postMoveActions, updateCollisionBlocks
  6. for each player: updateInternalActions, **update(dt60)**, **checkCollisions(dt60)**
  7. checkSpawnObjects, updateRotation, store getMaxPortalY
  8. postCollisionCheck, checkRepellPlayer, state triggers, updateCamera
- `updateEffects` (colour/pulse) runs once per *frame*, after all steps: visual only.

## Player (update / updateJump)
- Positions are **float** (CCPoint), velocities **double**, many intermediates float. Ported exactly.
- x move per step = playerSpeed * speedMultiplier * dt60 (5.77 * 0.9 at 1x; to confirm).
- Wave moves |dx| up or down per step (twice that when mini). Dash orbs set dy = dashY * dx.
- Gravity: cube uses m_gravity (+1992); ball/ship/ufo/wave/swing/spider use 0.958199.
- Falling speed caps at 15 and is rounded to 3 decimals every step.
- updateJump calls the CRT `rand()` every step (anti-cheat value). Random triggers use the same RNG,
  so our sim keeps one MSVC-style `rand()` per world and save states copy it.

## Collisions (checkCollisions / collidedWithObjectInternal / postCollision)
- checkCollisions: floor at y = 90 + half the player size (105 for a normal cube); death above the
  level top (+13992) or outside the mode's portal bounds, but only after **two** steps in a row.
- Objects are looked up in a section grid (3x3 sections around the player), solids are handled in
  reverse order, then hazards (rect, circle or rotated box).
- collidedWithObjectInternal decides land / head-hit / platformer wall / death per solid. Snap
  margin is 10 units (5 in platformer, 15 while stateBoostX > 0), 6 for flying modes.
- postCollision handles slopes leaving, squeeze deaths between two solids, and moving platforms.

## Still unknown (needs asm or more pseudocode)
- `xmmword_140623F50` (assumed {1,1,1,1}).
- updateJump UFO multiplier `v89` when playerIsFallingBugged() is true (unassigned in pseudocode).
- Float arguments lost on virtual / untyped calls (update, updateRotation, prepareMoveActions...).
- Virtual calls on the game layer at +1016 +1024 +1040 +1048 +1064 +1128 +1264 +1272 +1360 +1400.
- Default values of jumpVelocity (+1984) and speedMultiplier (+1976).
