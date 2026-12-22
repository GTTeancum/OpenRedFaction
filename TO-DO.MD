# Red Faction Xbox — to-do

Updated December 19. Finished work and old notes: `docs/TODO-HISTORY.md`.

## Open items

1. Floating props: need an example location (the original has no fall-to-floor step for props)
2. Multiplayer: catch the rare bot animation error (not seen in 4 of 5 five-minute console matches); bots barely fight with 6 bots and an idle player
3. Installer
4. Not yet seen on the console: props popping in, dropped item fading, Driller tunnel after a save
5. USER: five console checks below

## Waiting on you (USER)

1. Turn on 480p in the Xbox dashboard.
2. Play TRAINING to the end: lessons work, Xbox buttons shown, hands on into the campaign.
3. BOT MATCH goes straight to the name screen; back returns to the main menu.
4. EXIT GAME > Yes, and LT+RT+Back+Black in a level, both return to the dashboard.
5. Play the build on F:\OpenRedFaction: listen to the new PS2 menu sounds; try the Rail Driver.

## Work items

### Multiplayer (details in `docs/MP-BOTS-PS2.md`)
- See a dropped item fade on screen (drawn, not yet caught in view).
- Rare game error in the bot animation update (The Lobby, The Badlands). December 19 console matches (5 min each): seen once on The Badlands at about 2 min 15 s, inside the per-frame animation advance (scene.c pose advance, motion data rejected); not seen in four other runs (Lobby 4 bots, Badlands 4 bots twice, Badlands 6 bots). The Xbox memory log now records which motion check rejects the data (rf_motion_format_line) for the next occurrence.
- 6 bots with an idle player on The Badlands: only 13 bot shots and 1 death in 5 minutes (4 bots with the bot pilot: about 1,000 shots and 34 bot deaths). Not yet looked into.
- Waste Disposal Plant bots stuck 7-10% at a 4 m wall on the PS2 route (same wall on the PS2 map).
- PS2 route-start selection parked in `local/mp-sweep/ps2-route-start.patch` (full form untested).
- Check the PS2 arena maps against the PC maps the port uses.
- XEMU closed once 30 s into a Waterlogged run (re-run clean).

### Installer
- Builds the Xbox disc from the player's own PC game files and PS2 disc; ships only our code and the Orbitron font with its licence.

### Not yet seen on the console
- The Driller tunnel after loading a save (the test room cannot quick-save).
- Props popping in at the screen edge (off-screen props are now skipped).
- No submarine or APC seen fully destroyed (the driver dies from their own blasts first).

### Shelved
- Two-player split screen: about 8 fps (30 fps bar); code kept, unreachable. Notes in `docs/SPLIT-SCREEN-2P.md`.

## Setup notes

- Rebuild `Installed_Game`: `tools/extract_is6_cab.py` (PC disc archive), the disc's 1.20 patch, music.vpp from disc 2.
- Deploy: `tools/deploy_xbox_folder.py 10.0.0.231` → F:\OpenRedFaction; check with `tools/xbox_smoke.py 10.0.0.231`.
- Hardware harness stages to F:\RFCrash (E: is nearly full); `--shot-on-rocket` freezes on a rocket in flight. Its first run after a pause can report STALLED; rerun.
- PS2 menu sounds come from `tools/build_ps2_menu_pack.py` into `ps2menu.vpp`; without the pack the PC sounds play.
- Proofs live in `artifacts/proofs-*`; the cleanup script leaves them alone.
