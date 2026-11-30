# Changelog

## v0.1.6

### Added
- **Pathfinder menu** in the pause menu (bottom right). It has:
  - a list of every macro you have pathfound, with **Export** and delete buttons
  - **Pathfind**, which searches behind a progress screen
  - **Pathfind (live)**, which draws the path being explored in the level as it searches
  - **TPS** and **CPS limit** boxes, and a button for the mod settings
- **Macro exporter.** Export copies a macro to the mod's `exports` folder and opens it.
  The format is the tick rate on the first line, then `<frame> <p1> <p2>` on every press
  and release (1 down, 0 up).
- **Progress bar** while pathfinding, with a **Cancel** button.
- **Progress image** setting: any PNG or JPG, shown behind the progress bar.
- **TPS** setting (default 240). The simulator and macro use this rate.
- **CPS limit** setting (default 0, off). Presses in a path are kept at least
  `TPS / CPS` ticks apart.
- **Stop bot** button in the pause menu.

### Changed
- The search now runs on its own thread, so the game no longer freezes while it searches.
  The level stays paused until the search ends.
- Physics updated from the game's decompiled code (`PlayerObject::updateJump`,
  `GJBaseGameLayer::checkCollisions`):
  - gravity is now `0.958199 × dt × 0.9` per tick (0.21559 at 240 TPS, was 0.216)
  - y velocity is rounded to 3 decimals after gravity, as the game does
  - the 10 unit landing snap is now confirmed
- Macros are now saved in a `macros` folder inside the mod's save folder. Macros saved by
  older versions are not listed.

### Fixed
- Rows of orbs next to each other. The path could press on two ticks in a row, but the
  game needs the button released for a tick before the next orb counts. Presses are now
  at least 2 ticks apart, and playback releases after 1 tick.

### Still not supported
- Game modes other than cube, speed changes, portals, saws, slopes and most triggers.
  Levels using them are refused with the reason in the log.
