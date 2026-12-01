Pathfinder (GD 2.2081, Geode)

A Geode mod that finds a full set of inputs for a Geometry Dash level using its own copy of GD's physics, written from IDA pseudocode. Goal: Carmine Bullet and anything easier.

Layout
src/sim/ our physics (no Geode code, so it also builds and tests on its own)
Player.* player state, update, updateJump, buttons, landing, mode toggles
PlayerCollide.cpp blocks (land on top, head hits, moving blocks, inner-hitbox deaths)
PostCollision.cpp crushes, falling platforms, platform launches
Collision.cpp checkCollisions (floor, ceiling, corridor, objects, spikes)
ObjPhysics.* objects, hitboxes, portals, special blocks, the ship/ufo corridor
Rings.cpp orbs and pads
Step.cpp one physics step in GD's order
src/mod/ the Geode side (for now: a dump of physics values to the log)
docs/re/ reverse-engineering notes; docs/re/pseudo/ raw IDA pseudocode
tests/ simulator tests that run without the game
Build

Push to GitHub: the workflow in .github/workflows/build.yml runs the simulator tests and builds the Windows mod. The .geode file is in the run's "Build Output" artifact.

Install: put the .geode file in Geometry Dash/geode/mods/ and start GD.

Simulator tests on their own:

g++ -std=c++20 -O2 -ffp-contract=off tests/test_cube.cpp src/sim/*.cpp -o test_cube && ./test_cube

-ffp-contract=off matters: fused multiply-add changes rounding and breaks the match with GD.

The dump and the trace

The mod writes to the Geode log (Geometry Dash/geode/logs/, newest file):

[dump] lines on the first level start: physics values IDA doesn't show. Already used: see docs/re/02-dump-v0.2.0.md.
[trace] lines for the first 10 s of every attempt: player 1 after each physics step, and every click and release.

Compare the simulator with a real run (empty level, just the floor, for now):

g++ -std=c++20 -O2 -ffp-contract=off tests/replay.cpp src/sim/*.cpp src/export/*.cpp -o replay
./replay Geode_<date>.log 1                    # 1 = first attempt in the log
./replay Geode_<date>.log 1 --export run.txt   # also save that attempt's clicks as a macro
./replay --macro run.txt                       # run a macro in the simulator

It prints MATCH or the first step where the game and the simulator differ.

Macro format (export)
240          <- TPS
122 1 0      <- frame, player 1 held (1) / released (0), player 2 held / released
123 0 1
124 0 0

One line per frame where either player's state changes. A 0 is a release only if that player was held before; otherwise it just means "not held". "frame" = physics steps already done when the input happens (122 1 0: pressed after step 122, acts in step 123). Code: src/export/Macro.*.

Status
Part	State
Player update, updateJump (all modes)	ported (UFO gravity multiplier when "falling" still a guess)
Buttons, landing, gravity flips, ship toggle, switchedToMode	ported
Blocks (collidedWithObjectInternal)	ported; platformer walls TODO
Slopes	collidedWithSlopeInternal, preSlopeCollision and the postCollision slope parts ported (Slopes.cpp), slopeYPos exact
Speed portals	updateTimeMod ported: each speed has its own jump strength, gravity and x multiplier
Head hits, snap jumps, stopDashing, player control trigger	ported
Rotated hitboxes (OBB)	overlaps1Way exact; box size/angle from the asm; calculateWithCenter and the player's rotation pending
postCollision	crushes, squeezes, falling platforms, launches and slopes ported; platformer TODO
Verify mode (mod)	loads the real level into the simulator every attempt and logs the first step where it differs from the game ([verify] lines)
checkCollisions	floor, ceiling, corridor, out-of-bounds, objects, spikes ported
Portals	gravity, every mode portal, mini/normal size, dual gravity mirroring, corridor ported (hitbox back to 30x30 on exit assumed until resetPlayerIcon)
Orbs	ringJump, playerTouchedRing, resetTouchedRings ported (yellow, pink, red, blue, green, black, dash/gravity-dash start); custom, teleport, spider orbs TODO
Pads	ported and checked against the game: yellow 16, pink 10.4, red 20, gravity pad 12.8 then flip (6.4). Spider pad TODO
Dual / solo portals	toggleDualMode ported (player 2 mirrored, solo hands over to player 1); copyAttributes and a few helpers are placeholders
Teleport portals	teleportPlayer ported (linked exits, offsets, gravity); random exits and velocity override TODO
Touch triggers	playerTouchedTrigger ported; triggerObject (speed portals) is batch 13
Real-game match	v0.2.2 log: two floor-only cube attempts (439 steps, 2-3 jumps each) match the game exactly
Dash orbs	startDashing ported (angle conversion assumed; checked by the "[dash]" log)
Step	GD order without triggers/camera
Live values	jump velocity, speed multiplier, gravity, player hitbox (cube 30, wave 10) from the dump
Circle hitboxes	playerCircleCollision ported
Triggers	not started
Export (macro format)	reader/writer, press/release conversion, replay --export / --macro
Search, Human Clicks, TPS Bypass, Visualize	not started
