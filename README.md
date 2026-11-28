# Tickpath v0.1

A pathfinder mod for Geometry Dash **2.2081 on Windows**, written from scratch. It reads
the level, simulates the cube tick by tick, searches for jumps that reach the end and
plays them back in the game.

## Status

| Part | State |
|---|---|
| Simulator and search (`src/sim`) | Compiled and tested on Linux |
| Mod layer (`src/mod`) | Game function names checked against Geode bindings. **Never compiled or run** |
| Physics numbers (`src/sim/Sim.hpp`) | **Estimates, not checked against the game** |

Expect to fix a build error or two and to tune the physics.

## Supports

- Cube at normal speed and size, normal gravity
- Blocks and spikes (square or rectangular hitboxes, rotated in 90 degree steps)
- Decoration, coins (ignored) and a short list of visual triggers

Anything else (portals, orbs, pads, slopes, saws, speed changes, gameplay triggers) makes
it refuse the level and name the object IDs.

## Build

**On GitHub (nothing to install):** create a repository, push this whole folder including
`.github`, open the Actions tab, wait for the `Build` run and download the `tickpath`
artifact. It contains the `.geode` file.

**On your PC:** install the Visual Studio C++ build tools, CMake and the Geode CLI, then:

    geode sdk install
    geode sdk update 5.11.2
    geode sdk install-binaries
    git clone https://github.com/geode-sdk/bindings
    git -C bindings checkout 1605f500d053f8de122bf5c7dc6d17c24866e02e
    set GEODE_BINDINGS_REPO_PATH=C:\full\path\to\bindings
    geode build

## Use

1. Copy the `.geode` file to `Geometry Dash\geode\mods` and restart the game.
2. Turn off other bots, speed or TPS mods, Click Between Frames and Click Between Steps.
3. Make a test level in the editor: flat ground and one spike. Play it normally (not
   from the editor playtest).
4. Pause and press **Tickpath** (bottom right). The game may freeze briefly while it searches.
5. Don't touch the controls. Press the button again to turn the bot off.

## Tuning

Add things one at a time: one spike, three spikes, a block, a staircase. When a run
fails, look in the Geode log for:

| Log line | What to change |
|---|---|
| `moved ... sim expects ...` differs | `xSpeed` |
| `diverged` during a jump | `jumpVelocity`, `gravity`, `velocityStep` |
| `diverged` on landing or at an edge | `landingSnap` |
| `died` with no earlier divergence | Jump timing (`Input offset` setting) or hitbox sizes |
| `unsupported: object ID ...` for a visual trigger | Add the ID in `LevelReader.cpp` |

A non-zero input offset can itself cause a `diverged` line near a jump.

## Tests

    g++ -std=c++20 -O2 src/sim/*.cpp tests/test_sim.cpp -o test_sim && ./test_sim

The tests check the code against its own physics, including a comparison with brute force
on random layouts. They cannot tell whether the physics match the game.

## Fair play

After the bot is used, the mod marks the attempt as a test run so progress should not be
saved. This is untested. Use unrated levels and never submit bot runs as your own.
