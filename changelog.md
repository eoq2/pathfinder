# v0.2.5
- Verify mode: every attempt, the real level and both players are loaded into the simulator, which then runs beside the game with your clicks. The first step where they differ is logged as "[verify] DIFF" with every differing value and the objects nearby; a clean run logs "[verify] ... matched". Object hitboxes are also checked against the game's own.
- Simulator, all cube physics: slopes, rotated hitboxes (including the spinning cube's box), speed portals (each speed has its own jump strength, gravity and x speed), head hits, snap jumps, ending dashes, reverse, player control and gravity triggers, the game's collision order (sections sorted by object id).
- CI: checks for names that Windows headers turn into macros (far, near, ...).

# v0.2.4
- Simulator: dual and solo portals, teleport portals, touch-triggered triggers.


# v0.2.2
- Logs pad strength ("[pad]") and dash direction ("[dash]") from the real game.
- Simulator: pads, boostPlayer, reversePlayer, startDashing.


# v0.2.0
- New start: simulator written from GD 2.2081 pseudocode (cube, ship corridor, blocks, spikes, portals, orbs).
- Mod writes a "[dump]" of physics values to the log when a level starts.
