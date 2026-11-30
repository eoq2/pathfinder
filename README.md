# Pathfinder (GD 2.2081, Geode)

A Geode mod that finds a full set of inputs for a Geometry Dash level using its own copy of GD's
physics, written from IDA pseudocode. Goal: Carmine Bullet and anything easier.

## Layout
- `src/sim/` our physics (no Geode code, so it also builds and tests on its own)
  - `Player.*` player state, update, updateJump, buttons, landing, mode toggles
  - `PlayerCollide.cpp` blocks (land on top, head hits, moving blocks, inner-hitbox deaths)
  - `PostCollision.cpp` crushes, falling platforms, platform launches
  - `Collision.cpp` checkCollisions (floor, ceiling, corridor, objects, spikes)
  - `ObjPhysics.*` objects, hitboxes, portals, special blocks, the ship/ufo corridor
  - `Rings.cpp` orbs and pads
  - `Step.cpp` one physics step in GD's order
- `src/mod/` the Geode side (for now: a dump of physics values to the log)
- `docs/re/` reverse-engineering notes; `docs/re/pseudo/` raw IDA pseudocode
- `tests/` simulator tests that run without the game

## Build
Push to GitHub: the workflow in `.github/workflows/build.yml` runs the simulator tests and builds
the Windows mod. The `.geode` file is in the run's "Build Output" artifact.

Install: put the `.geode` file in `Geometry Dash/geode/mods/` and start GD.

Simulator tests on their own:
```
g++ -std=c++20 -O2 -ffp-contract=off tests/test_cube.cpp src/sim/*.cpp -o test_cube && ./test_cube
```
`-ffp-contract=off` matters: fused multiply-add changes rounding and breaks the match with GD.

## The dump
Open any level. The mod writes lines starting with `[dump]` to the Geode log
(`Geometry Dash/geode/logs/`, newest file, or the in-game console if enabled in Geode's settings).
Send those lines back: they fill in values the simulator still guesses.

## Status
| Part | State |
|---|---|
| Player update, updateJump (all modes) | ported (UFO gravity multiplier when "falling" still a guess) |
| Buttons, landing, gravity flips, ship toggle, switchedToMode | ported |
| Blocks (collidedWithObjectInternal) | ported; slopes and platformer walls TODO |
| postCollision | crushes, squeezes, falling platforms, launches ported; slopes and platformer TODO |
| checkCollisions | floor, ceiling, corridor, out-of-bounds, objects, spikes ported |
| Portals | gravity, mode portals, dual gravity mirroring, corridor ported; other mode toggles are flag-only |
| Orbs | ringJump ported (yellow, pink, red, blue, green, black, dash/gravity-dash start); custom, teleport, spider orbs TODO |
| Pads | dispatch ported; the velocity part (PlayerObject::bumpPlayer) TODO |
| Step | GD order without triggers/camera |
| Triggers | not started |
| Search, Human Clicks, TPS Bypass, Visualize, Export | not started |
