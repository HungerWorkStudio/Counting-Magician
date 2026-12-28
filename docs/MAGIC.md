# Magic tracker for the Metalio E-Ink 4 Plus

Added to ryancarlmercer/metalio-eink4-plus-firmware (MIT), commit 7728854 (v0.5.0 era). If it has moved on, apply magic.patch instead of uploading folders. An earlier version ran on the device; **the changes since then have not been compiled or run on one.**

## Using it
Home > Magic. Choose 2 to 8 players, then the game type: **Commander** (40 life, commander damage listed for
every player), Standard (20), 25 or 30 life.

| Where | Action |
|---|---|
| Anywhere | Printed keys: back / forward one phase (or turn). HOME: to the table; on the table, leave. |
| Anywhere | VOL+: undo (12 deep) |
| Table | Tap the left / right of a player: -1 / +1. Hold: 5. Tap the name or middle: their screen. |
| Table | VOL-: forward. POWER: menu. |
| Player | Tap the left / right of a counter: -1 / +1. Hold: 5. Swipe: next page. |
| Player | Add counter: pick a type, with its usual name or your own. Edit: rename or remove an added one. |
| Player | Commander damage comes off life too (minus puts it back). |
| Player | Give turn, Knock out, Colors (deck color symbols), Setup (rename; partner commanders) |
| Stack | Add spell, Combat (declare attackers, declare blockers, combat damage), Resolve, tap to name or remove |
| Menu | New game, phases on/off, stack on/off, dark mode, random first player, leave |

Poison is always listed. Turns go in seat order, skipping players knocked out. While the stack has items,
going forward opens the stack instead. "LOSES?" shows at 0 life, 10 poison or 21 damage from one commander.
The combat entries are reminders: they don't change life totals.

The counter names are in `custom/counters.txt` on the SD card (`Name|Short`, one per line).
The game is in `custom/mtg.sav` and survives power off.

## Build with GitHub (no tools on your computer)
1. Fork https://github.com/ryancarlmercer/metalio-eink4-plus-firmware on GitHub.
2. In your fork: Add file > Upload files. Drag in the `main`, `tools`, `test` and `docs` folders from the zip. Commit.
3. Add file > Create new file, name it `.github/workflows/build.yml`, paste that file's contents. Commit.
4. Actions tab (enable workflows if asked) > Build firmware > open the run > download `firmware`, unzip it.

**Updating your fork:** upload `main`, `test` and `docs` again, commit, and download the new build.

## Install
1. Copy `Metalio-E-Ink4-Plus.bin` to the top folder of the microSD card.
2. Restart. The stock firmware offers to upgrade: accept. It goes in the second slot; stock stays.
3. Back to stock: System > Boot stock firmware.

A stock network update overwrites the second slot: repeat the install. Wi-Fi update is turned off in this
build so it can't replace itself with the original. Back up the SD card first.

## Check on the device first
A saved game from the previous version is not carried over.
Back / forward keys, dark mode ghosting, fast repeated taps (a screen refresh may swallow one), ghosting after many partial refreshes, sleep and wake
with a game open, and power off then on (the game should come back).

## Test on a computer
    python3 test/mtg_sim.py
