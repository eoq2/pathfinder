# v0.2.7
- Simulator: rotated objects use the bounding box of their rotated hitbox (fixes tilted portals, spikes and pads being missed), exact "facing down/left" checks (vertically flipped gravity pads now work), the anti-cheat spike is ignored completely.
- Verify: fields the game sets later in the same step are no longer reported as differences.

# v0.2.6
- Simulator: the cube's spin (it turns the player's hitbox for rotated objects), the anti-cheat spike no longer kills at the start of an attempt, a slope bookkeeping fix.
- Verify mode: uses the game's exact time each step, says when the end of the level is reached, logs the first hidden difference (a value that differs before the position or death does), compares the spin, and leaves known noise out of the lists.

# v0.2.5
- Verify mode: every attempt, the real level and both players are loaded into the simulator, which then runs beside the game with your clicks. The first step where they differ is logged as "[verify] DIFF" with every differing value and the objects nearby; a clean run logs "[verify] ... matched". Object hitboxes are also checked against the game's own.
- Simulator, all cube physics: slopes, rotated hitboxes (including the spinning cube's box), speed portals (each speed has its own jump strength, gravity and x speed), head hits, snap jumps, ending dashes, reverse, player control and gravity triggers, the game's collision order (sections sorted by object id).
- CI: checks for names that Windows headers turn into macros (far, near, ...).

# v0.2.4
- Simulator: dual and solo portals, teleport portals, touch-triggered triggers.

# v0.2.3
- "[trace]" lines also log the live player position (nx/ny); pad strengths and the gravity pad.

# v0.2.2
- Logs pad strength ("[pad]") and dash direction ("[dash]") from the real game.
- Simulator: pads, boostPlayer, reversePlayer, startDashing.

# v0.2.1
- "[trace]" lines: player 1 after every physics step (first 10 s of each attempt) and every click, for tests/replay.cpp.
- Runtime hitbox dump at steps 1 and 120.
- Macro export format (TPS line, then "frame p1 p2" on every change) in src/export/Macro.*.

# v0.2.0
- New start: simulator written from GD 2.2081 pseudocode (cube, ship corridor, blocks, spikes, portals, orbs).
- Mod writes a "[dump]" of physics values to the log when a level starts.
