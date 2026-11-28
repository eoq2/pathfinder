# Tickpath

An experimental pathfinder mod for **Geometry Dash 2.2081 on Windows**, built with
[Geode](https://geode-sdk.org). It reads a simple cube level, finds where to jump and
plays those jumps back in the game.

> **This project is AI-made.** The code, tests and documentation were written by Claude,
> an AI model made by Anthropic, at the request of the repository owner. It is
> experimental, so read the code before you rely on it.

## How it works

1. **Reads the level** when you press the **Tickpath** button in the pause menu.
2. **Simulates the cube** at 240 ticks per second, using its own physics rather than the
   game's.
3. **Searches for jumps** that reach the end, trying paths that keep a safety distance
   from obstacles first.
4. **Centers each jump** in its safe timing window, so small timing errors are less likely
   to cause a death.
5. **Plays the jumps back** in the game.

## Status

Version 0.1.0. The mod has worked in game, but **not on every attempt**.

- The physics numbers are estimates and have not been verified against the game.
- The simulator and search have automated tests. These check the code against its own
  physics, so they can't show that it matches the real game.

## Supported levels

| Supported | Not supported |
|---|---|
| Cube at normal speed, size and gravity | Other game modes and speed changes |
| Blocks and spikes with rectangular hitboxes, rotated in 90 degree steps | Saws, slopes and tilted objects |
| Decoration and coins (ignored) | Portals, orbs and pads |
| A short list of visual triggers | All other triggers |
| Classic levels | Platformer, dual and two-player levels |

If a level contains something unsupported, the mod refuses it and writes the reason to
the log.

## Install

You need Geometry Dash 2.2081 on Windows with Geode installed.

## Use

1. Turn off other bots, speed or TPS mods, Click Between Frames and Click Between Steps.
2. Start with a test level, such as flat ground and one spike. Play it normally, not
   through the editor playtest.
3. Pause and press **Tickpath** (bottom right). The game may freeze briefly while it
   searches.
4. Don't touch the controls. Press the button again to turn the bot off.

The **Input offset** setting moves every jump later (positive) or earlier (negative), in
ticks. It applies at the next search.

## Troubleshooting

Logs are in `Geometry Dash\geode\logs`.

| Log line | What it points to |
|---|---|
| `unsupported: ...` | The level uses something the mod can't simulate |
| `moved ... units ..., sim expects ...` with different numbers | Wrong horizontal speed (`xSpeed`) |
| `diverged at tick ...` during a jump | Jump physics (`jumpVelocity`, `gravity`, `velocityStep`) |
| `diverged at tick ...` on landing or at an edge | Landing behavior (`landingSnap`) |
| `died at ...` with no earlier divergence | Jump timing or hitbox sizes |

The physics values are in [`src/sim/Sim.hpp`](src/sim/Sim.hpp). A non-zero input offset
can itself cause a `diverged` line near a jump.

## Project layout

| Path | Contents |
|---|---|
| `src/sim` | Simulator and search, with no game code |
| `src/mod` | Level reader, pause menu button, playback and logging |
| `tests` | Standalone tests for the simulator and search |

Run the tests with:

    g++ -std=c++20 -O2 src/sim/*.cpp tests/test_sim.cpp -o test_sim && ./test_sim

## Fair play

After the bot is used, the mod marks the attempt as a test run so that progress should
not be saved. This safeguard is untested. Use unrated levels and never submit bot runs as
your own.

Tickpath is an unofficial project and is not affiliated with RobTop Games or the Geode
team.
