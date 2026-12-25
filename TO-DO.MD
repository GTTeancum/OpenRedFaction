# Red Faction Xbox — to-do

Updated December 25. Finished work and old notes: `docs/TODO-HISTORY.md`.

## Open items

1. Floating props: USER marks examples in the game (hold Back, then White + right trigger, crosshair on the prop); also possible in the PC test build with the M key, no console needed
2. Multiplayer: run a scripted two-player match with bots on the console (frame rate, both views, scores); the same run shows the December 22 bot fixes
3. Installer: done and checked in XEMU; still to do: copy a folder it made to the console by FTP and start it
4. Not yet seen on the console: props popping in, dropped item fading, Driller tunnel after a save
5. Engine audit led by the single-player scripts: finished, all six batches (chapters 3 to 20). USER: play the final boss fight (L20S2) in the PC build
6. USER: five console checks below

## Waiting on you (USER)

1. Turn on 480p in the Xbox dashboard.
2. Play TRAINING to the end: lessons work, Xbox buttons shown, hands on into the campaign.
3. BOT MATCH asks One Player or Two Players vs. Bots (two needs a second controller); back returns to the main menu.
4. EXIT GAME > Yes, and LT+RT+Back+Black in a level, both return to the dashboard.
5. Play the build on F:\OpenRedFaction: listen to the new PS2 menu sounds; try the Rail Driver.

## Work items

### PC test build (December 23)
- `PC_Build/OpenRedFaction.exe`; keys in `PC_Build/CONTROLS.txt`; rebuild with `python tools/build_pc_game.py`.
- It is the Xbox program itself (renderer, sound, input, saves, menus) over `src/platform/pc/host`, which runs the graphics chip's commands on Direct3D 9 and the sound voices on XAudio2. L1S1 matched XEMU at 720p: 0.01% of pixels visibly different.
- Checked by scripted keys: menus, intro movie, L1S1, quick save/load, bot match with one and two players, weapons, Jeep, Fighter, prop marker. Not checked: real mouse capture in a focused window, Alt+Enter, a real controller.
- Remote Desktop (December 23): it sends pointer positions, which the game ignored, so the mouse did nothing; positions now turn the view, also at the screen edge. F10 pauses and minimises. Esc held across the pause no longer flips it on and off. USER to confirm over the remote connection.
- It does not show console speed or memory limits: ordinary game memory is not counted there.
- Test options: `--hidden`, `--behind`, `--keys file`, `--shots folder every count`, `--sound file`, `--root folder`.

### Engine audit from the single-player scripts, batch 6: chapters 19, 20 (December 25)

- Fixed: Masako's Fighter hovered and never attacked. Enemy Fighters, submarines and APCs only noticed targets within gun range (25 units); now 100, or the gun range if longer.
- Fixed: enemy craft face the target while moving in any direction, close in when far or out of sight, and drift between points while shooting. Seen in pictures in L20S2. "Hold position" craft (L7S3, L12S1) stay put.
- Fixed: attack ranges authored in the level (L1S3, L5S4, L12S1) are used by vehicles.
- Fixed: the player can no longer board a craft that has an enemy pilot.
- Fixed, L20S2: Teleport_Player moves the craft with the player in it (tried with the L15S1 APC); the abandoned Fighter goes when the finale scene starts; the hangar lift trigger 18344 is off after it.
- Fixed, L10S4: a dying rock snake crushes a player under it and shakes the screen.
- Saves pass on all sections except L20S3 (bomb puzzle, no saving there).
- Fixed: a crash after a quick load or level change when a character raised the alarm before the next picture was drawn (caught in L19S2B). Ten loads there since, no crash.
- Fixed: a cutscene start now removes shots in flight and placed charges without exploding them, and stops looping sounds. A grenade in mid-air vanished; the sound side is from the log only.
- Checked since: the L20S2 lift trigger goes off after the scene; an unpiloted Fighter is removed when the scene starts (log only); boarding the L1S3 enemy APC is refused, and works with its pilot switched off; that APC and the L5S4 submarine 3955 turn, move and fire.
- In normal play the player cannot get a Fighter in L20S1 (clamped) or L20S2 (all piloted), so the Fighter rules of the finale are a safety net.
- Not run: the finale played start to finish; anything on the console.
- Unconfirmed: the original's maximum firing distance (weapon field +cc; its writer was not found). Ours fires within attack range.

### Engine audit from the single-player scripts, batch 5: chapters 15, 17, 18 (December 25)

- Fixed: vehicles not driven by the player never set off triggers. L18S2 Fighter 10066 now crashes and blows up (seen in pictures); this also affects vehicle triggers in chapters 1, 3 and 5.
- Fixed: Attack on a prop or pickup (L18S1 8559, L18S2 8579). Saving mid-attack works.
- Fixed: flying turrets, drones, mutants and creatures forget a target after their class's blind pursuit time.
- Fixed: L15S4 save would not load (character standing on a lift at level start).
- Fixed: Remove_Object on a particle emitter (L15S4 fire hose). Command accepted; the spray stopping was not seen.
- All ten sections saved and loaded; also L1S3, L5S4, L7S3 and L12S1 after the vehicle trigger change.
- Not run: L1S3 APC reaching its triggers, Stationary Turret and mutants giving up a chase, anything on the console.
- The blind pursuit clock of non-soldiers restarts on load.

### Engine audit from the single-player scripts, batch 4: chapters 12, 13, 14 (December 25)

- Fixed: vehicles no longer lose their steering while the wheels rest on the floor; the L12S1 Jeep driver follows his whole route; Driller, APC, Jeep and Fighter run people over; a character put to sleep by a script wakes for good on its next order; authored props are carried in the hand (disk, keycard) and dropped by Drop_Weapon.
- Fixed in saving: standing open airlock doors (L13S1, L14S1, L14S2) refused a save; a guard placed just above the floor (L13S1) refused a load. All seven sections saved and loaded; L12S1, L13S1 and L14S1 again after the vehicle changes.
- Checked on the PC build: the L12S1 ride to its end with the Jeep kept alive by a temporary test change (ten guards run over), driving a Jeep by hand (L10S1). Not checked: driving the Driller or APC with the steering change, a clear picture of a carried prop, all of it on the console.
- Gap: a moving vehicle stops against a player on foot; the original kills the player.

### Engine audit from the single-player scripts, batch 3: chapters 9, 10, 11 (December 24)
- Fixed: scripted blackouts fade and can kill the player; fish, bats and other creatures roam, patrol and follow orders in three dimensions; rigid robots patrol; characters authored asleep stay asleep until an order wakes them; hidden characters no longer walk; guards no longer stick where a wall meets a slope.
- Fixed in saving: a tilted creature stopped a load (L9S2); a grenade carrier (15 in eight levels) or anyone on a lift (L11S1) stopped every save; so did swimming (L10S3, L10S4); an empty submarine at a dock (L10S4) stopped a load. All eleven sections of chapters 9 to 11 were saved and loaded once, near their start.
- Checked on the PC build: fade and death, roaming, both stuck guards, quick save and load. Not checked: a sleeper woken by an order, all of it on the console.
- Old saves: support not needed before release (USER, December 24).

### Engine audit from the single-player scripts, batch 2: chapters 6, 7, 8 (December 24)

- Fixed: cutscene sound mixes and freeze, hidden characters held back while in view, alarm sends guards running to the player, Teleport_Player leaves the vehicle first, the L7S2 Fighter can be boarded, a vehicle travels with the player between sections (saves included). Details: docs/ENEMY-AI.md.
- Run and fixed: Teleport_Player out of a vehicle (L7S3) and saving during an alarm. The driven vehicle now sets off triggers; the PC build reads the controller only while its window has focus. Not checked: music_stream unit test, all of it on the console.
- A vehicle only travels when the next section has one of the same class; otherwise the player arrives on foot.
- Gaps: Set_AI_Mode on seated riders; loose objects and bodies travelling through Load_Level; Remove_Object on ambient sounds; projectiles and looping ambience at cutscene start; RFCS_10 is not in the archive.

### Engine audit from the single-player scripts, batch 1: chapters 3, 4, 5 (December 24)
- 14 level sections read for scripting and character switches; each one followed into RF.exe and compared with our source. All fixes are in the engine, none per level. Rules and addresses: `docs/ENEMY-AI.md`.
- Added: characters placed dead, ten per-character designer switches, holstered weapons, triggers set off by shooting, attached to a character or tied to a prop.
- Corrected: timed invulnerability now ends, scripted kills work on protected characters, a busy speaker drops the new line, an attack order during a walk waits for arrival, doors the player opens make noise.
- Checked on the PC build: placed bodies (L3S1, L1S1, L2S1) including save, reload and a save from before this work; a holstered guard drawing (L5S1); a shot trigger (L1S3). Not exercised: the prop triggers, door noise, scripted kills, timed invulnerability; anything on the console.
- Left open: an attack order waiting for arrival is not saved; a character following the player also drops lines in the original; dwell time on a shot trigger.

### Character behaviour audit: RF.exe against our source (December 23)
- Every AI decision routine in RF.exe's 401000-40cc00 range and the entity routines behind it were read against ours; rules and addresses in `docs/ENEMY-AI.md`.
- Added: fear and panic (gunfire, bodies, explosions, burning, being hit), holding fire while a friend is in the line, running from a manned vehicle, and security cameras (sweep, spot the player, send their linked guards, set off their alarm, destructible).
- Checked on the PC build only: cameras drawn, turning, spotting and sending guards on L2S1 and L3S1; saves made before this still load. Not seen yet: a camera setting off an alarm (L6S2, L6S3, L8S2) or being shot down; anything on the console.
- Known differences left: nobody shoots loose remote charges; unarmed characters do not run from the player's vehicle; patrolling civilians and armed non-hostile characters skip the new flee; vehicles driven by characters are not feared; cameras react only to the player, and after a load they are whole again and restart their sweep.
- The L1S1 guards 8323 and 8336 cannot be killed while their scripted scene runs: the level file makes them invulnerable, as in the original.

### Enemy accuracy (December 23)
- Enemies used the Impossible aim on every difficulty. From RF.exe 4c8770 (PS2 1ce300, same table): the aim cone is now widened 1.8 / 1.5 / 1.2 / 1.0 from Easy to Impossible, for bots too.
- Waits between shots from 425830: automatic weapons at half the player's rate, others a random 0 to 0.2 s extra; rail and fusion 6 s, rocket 4 s.
- Pistol guards against a standing player on Easy (PC build): 17% hits at 12 to 20 m (31% with the old aim), 8% past 20 m (31%). USER to judge the feel.

### Floating props
- The marker saves the level, the player's position and view, the prop, its position now and in the level file, and its gap to what is below, in `F:\OpenRedFaction\prop-marks.txt`. Copies of a new build leave that file alone.
- `python tools/get_prop_marks.py` fetches it (reads the console). Saving the file is not tried on the console yet; from a disc it shows NOT SAVED.

### Multiplayer (details in `docs/MP-BOTS-PS2.md`)
- Two players vs. bots in split screen (December 22, XEMU only): its own route in the BOT MATCH menu, beside the unchanged one-player match. Each player has a name, character, score and view, sees the other, and can hurt the other. Notes in `docs/SPLIT-SCREEN-2P.md`.
- Console run, not done yet (both players scripted, 4 bots, no controllers): `python tools/xemu_crash_hunt.py --target hardware --level dm05.rfl --archive levelsm.vpp --mp 4 0 0 --mp-second elite:default --input combat --seed 7 --bot-pilot --aim --frames 7200 --seconds 240`. Read the frame rate for both views and look at a picture. Last console figure (December 20): about 25 fps with two players, 56 with one. If it is too slow, the two-player menu route comes out and one-player stays as it is.
- See a dropped item fade on screen (drawn, not yet caught in view).
- Bots stopped when the player died (December 22, fixed, XEMU only): the route step returned early for every bot while the player was dead, and first-life bots start friendly to each other. Bots now drop a dead human and, until a human is back, treat each other as hostile (port rule, user request). The Badlands, 6 bots, player left dead: about 1,000 shots and 45 bot deaths by frame 10,740; before, 13 shots and 1 death.
- Rare bot animation error (The Lobby, The Badlands): a respawned bot restored its first-frame pose without counting the clip it plays, one clip per respawn, so a clip in use could be released. Fixed December 22; `rf_scene_mp_clip_refs` audits the counts (none wrong over 26 respawns at the last check). The error itself was never reproduced, so this is the likely cause, not a proven one; `rf_motion_format_line` still records any recurrence.
- Waste Disposal Plant bots stuck 7-10% at a 4 m wall on the PS2 route (same wall on the PS2 map).
- PS2 route-start selection parked in `local/mp-sweep/ps2-route-start.patch` (full form untested).
- Check the PS2 arena maps against the PC maps the port uses.
- XEMU closed once 30 s into a Waterlogged run (re-run clean).

### Installer
- Builds the Xbox disc from the player's own PC game files and PS2 disc; ships only our code and the Orbitron font with its licence.
- The program is `build/installer/OpenRedFactionInstaller.exe` (37 MB, no terminal). One dark screen: destination folder, PC disc 1, PC disc 2, PS2 disc, Start, progress bar. The finished game, default.xbe included, is put straight in the destination folder, ready for FTP. A folder that already holds other files gets an `OpenRedFaction` folder inside it instead; a line under the destination box says so, with the full path, before Start.
- Checked December 22: the packaged window did a full install from the three disc images in under 85 seconds without Python on the path; the folder's contents start in XEMU. Closing it mid-install removes the unfinished files; a wrong disc is named before any slow work. From unpatched discs only two archives differ from the tester package: the 1.20 patch's own changes (one text table, one font, six chest textures).
- Command line: `--pc` (twice), `--ps2`, `--out`, optional `--iso FILE`; messages go to a `.log` beside the program.
- It contains our code and the Orbitron font only: the PS2 pictures use our own decoder (`tools/ps2_tiles.c`) and the disc image our own writer (`tools/xdvdfs.py`).
- To rebuild it, see the top of `tools/build_installer.py`.

### Not yet seen on the console
- The Driller tunnel after loading a save (the test room cannot quick-save).
- Props popping in at the screen edge (off-screen props are now skipped).
- No submarine or APC seen fully destroyed (the driver dies from their own blasts first).

## Setup notes

- Rebuild `Installed_Game`: `tools/extract_is6_cab.py` (PC disc archive), the disc's 1.20 patch, music.vpp from disc 2.
- XEMU harness: `local/runtime` and `local/xemu-harness/pacing-base.qcow2` are copies from `C:\Games\Emulators\xemu` (used read-only); disc images stay in this project folder.
- Deploy: `tools/deploy_xbox_folder.py 10.0.0.231` → F:\OpenRedFaction; check with `tools/xbox_smoke.py 10.0.0.231`.
- Hardware harness stages to F:\RFCrash (E: is nearly full); `--shot-on-rocket` freezes on a rocket in flight. Its first run after a pause can report STALLED; rerun.
- PS2 menu sounds come from `tools/build_ps2_menu_pack.py` into `ps2menu.vpp`; without the pack the PC sounds play.
- Proofs live in `artifacts/proofs-*`; the cleanup script leaves them alone.
