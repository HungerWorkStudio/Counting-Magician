# Magic tracker for the Metalio E-Ink 4 Plus

Added to ryancarlmercer/metalio-eink4-plus-firmware (MIT), commit 7728854 (v0.5.0 era). If it has moved on, apply magic.patch instead of uploading folders. **Not yet compiled for the device or run on one.**

## Using it
Home > Magic. Choose 2 to 8 players and 20, 25, 30 or 40 life.

| Where | Action |
|---|---|
| Table | Tap the left / right of a player: -1 / +1. Hold: 5. |
| Table | Tap a player's name or the middle: their counters |
| Table | VOL-: next step (or turn). VOL+: undo (12 deep). POWER: menu. HOME: leave. |
| Player | Tap the left / right of a counter: -1 / +1. Hold: 5. |
| Player | Cmdr dmg tab: damage taken from each commander; it comes off life too (minus puts it back). |
| Player | Partner: that player has two commanders, tracked separately (A and B). |
| Player | Give turn, Knock out, Rename. Printed arrow keys: previous / next player. Swipe: next page. |
| Stack | Add (who, what), tap an item to name or remove it, Resolve top (also VOL-) |
| Menu | New game, phases on/off, stack on/off, previous step, random first player |

Turns go in seat order (player 1, 2, ...), skipping players knocked out. While the stack has items,
"Next step" opens the stack instead. "LOSES?" shows at 0 life, 10 poison (the first counter) or 21 damage from one commander; you decide whether to knock out.
The table shows the most damage taken from any one commander as "Cmdr 12".

The counter names are in `custom/counters.txt` on the SD card (`Name|Short`, one per line; keep poison first).
The game is in `custom/mtg.sav` and survives power off.

## Build with GitHub (no tools on your computer)
1. Fork https://github.com/ryancarlmercer/metalio-eink4-plus-firmware on GitHub.
2. In your fork: Add file > Upload files. Drag in the `main`, `tools`, `test` and `docs` folders from the zip. Commit.
3. Add file > Create new file, name it `.github/workflows/build.yml`, paste that file's contents. Commit.
4. Actions tab (enable workflows if asked) > Build firmware > open the run > download `firmware`, unzip it.

## Install
1. Copy `Metalio-E-Ink4-Plus.bin` to the top folder of the microSD card.
2. Restart. The stock firmware offers to upgrade: accept. It goes in the second slot; stock stays.
3. Back to stock: System > Boot stock firmware.

A stock network update overwrites the second slot: repeat the install. Wi-Fi update is turned off in this
build so it can't replace itself with the original. Back up the SD card first.

## Check on the device first
Fast repeated taps (a screen refresh may swallow one), ghosting after many partial refreshes, sleep and wake
with a game open, and power off then on (the game should come back).

## Test on a computer
    python3 test/mtg_sim.py
