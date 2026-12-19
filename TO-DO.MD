# Red Faction Xbox — to-do

Updated December 18. Finished work and old notes: `docs/TODO-HISTORY.md`.

## Open items

1. Floating props: need an example location (the original has no fall-to-floor step for props)
2. Driller does not visibly dig (user saw it on the console Dec 18): ctf06 run accepted 4 bites along the wall face (contact stays on the same z plane, so it never bores in), then refused 37 more as undiggable ground. Bite timing: worst frame 0.04 s
3. PS2 menus: back-out sound and popup layouts
4. Rail Driver hits on characters and vehicles use the ordinary effects
5. Multiplayer: a few bot gaps and a rare bot animation error
6. Installer
7. Not yet seen on the console: props popping in, dropped item fading, Driller tunnel after a save
8. USER: four console checks below

## Waiting on you (USER)

1. Turn on 480p in the Xbox dashboard.
2. Play TRAINING to the end: lessons work, Xbox buttons shown, hands on into the campaign.
3. BOT MATCH goes straight to the name screen; back returns to the main menu.
4. EXIT GAME > Yes, and LT+RT+Back+Black in a level, both return to the dashboard.
5. Play the build on F:\OpenRedFaction: listen to the new PS2 menu sounds; try the Rail Driver and Driller.


## Character RE pass (started December 18, closed December 18)

Source: full decompiled export of the original PC game, `local\re\rf_all.c`
(7,248 functions; regenerate with Ghidra's ExportAllDecompiled script on the
`local\ghidra` project). Not tracked.

Done, untested (no live tests):
- Floating characters: catatonic characters skipped the ground step, so they
  hung where placed (intro level: miners and guards 65-95 cm up). The original
  frame loop (487e00) runs every character's ground check regardless of AI
  mode; falling mode 8 also added.
- Enemy sight: replaced the stand-in (20 m, 120 degrees, every 30 frames) with
  the original (403a80/401de0/4020c0): range is the larger of 100 m and the
  weapon range, field of view from each type's $FOV (guards 180 degrees), scans
  every 600/450/300/200 ms by difficulty.
- Loading spinner from Perfect Dark X (eight dots, bottom centre).
- Enemy awareness finished against 401de0/403a80/403bb0/408ac0
  (`src/diagnostic/scene_ai_sight_rules.inc`): affiliation hostility table
  593b70 (friendly characters now fight unfriendly ones, outcasts fight
  everyone), nearest visible target wins between the player and characters,
  original disguise rules (seen when the gun is drawn, within 4 m, for 1 s
  after firing, during an alarm, or once anyone is attacking you), allies
  alerted by an acquisition skip their next field-of-view test, alternating
  body/eye sight origin, mode 11 needs fresh gunfire, target-spotted shout from
  personas.tbl ($Alert / $Under Alert) with a global 6-10 s cooldown that
  alerts armed listeners within 10 m.
- AI noise and alert responses (408280 and its callers): player gunfire now
  carries 40 m (was 16), characters' gunfire alerts hostile listeners within
  40 m, footsteps alert hostile guards within 3 m (not while the disguise
  holds), the spotted shout sends listeners to investigate / civilians to flee
  for a player target and alerts hostile listeners for a character target,
  alarm-linked guards play their $StartleSnd yelp and alert within 10 m,
  alarm-runner guards use the same original sight rules, turret operators
  hear moving/landing/firing.
- Room hearing (408280, written, not yet run): listeners only hear when
  their room is in the player's current view (room byte +0x160, set by the
  4d4860 portal walk), rail gun holders excepted; a listener in the noise
  source's room hears from up to 1000. Friendly characters never hear (408398
  excludes affiliation 2, so the old "friendly investigate" item was wrong);
  outcasts now react to player gunfire like hostiles.
- Combat behaviour compared against the original Attack mode (405af0) and its
  helpers: target visibility/last-seen (402180), blind-pursuit give-up (class
  $Blind Pursuit Time), repositioning (406820), crouch (4068f4), stand ground,
  range (401cc0), flee from unattackable targets (4085f0) are all already
  ported. Not ported: multiplayer-only bot pieces (4027a0/402890/4028f0/
  402970), weapon loop-sound upkeep (406f40), and AI modes 5, 10 and 12
  (404dc0/404b60) that only authored default modes reach. Without seeing it
  play, the code comparison alone does not show why combat feels basic;
  needs a description of what looks wrong.
- Body carrying (4a1660/4897d0/409760/409d80/409a90, written, not yet run):
  Use picks up a human corpse within 2.5 m that the player faces, hides it and
  holsters the weapon; Use again drops it 1.5 m ahead if the way is clear,
  else plays the refusal sound; death drops it, a level change ends it;
  carrying blows the disguise. Port differences: the dropped body is snapped
  to the floor instead of falling, no clutter-in-front check, no third-person
  carry animation (the body is simply hidden while carried, as in the
  original first-person view).

- Weapon-ready posture (407310/407420/41f950/41f400, written, not yet run):
  characters never got the ready flag and the state picker only ever chose
  stand/walk, so the gun came up only for the firing clip. Now a character
  with a target becomes ready (idle_to_ready first for the few non-humanoid
  classes that author it: drone, commander; ready_to_idle when they lose the
  target), humanoids stay ready once alerted, and the picker chooses
  attack_stand/attack_walk/attack_run, run at speed mode 1, cower/flee_run in
  flee mode and flail_run in mode 17. Fast idle (41f6c1, written, not yet
  run): a standing combat character still drifting faster than 0.3 of its
  speed keeps its moving state, except stand-ground (authored style 3).
- AI parity sweep (written, not yet run): "spotted you" shout cooldown now
  adds the line's length (403cd5); an NPC flamethrower keeps its fire clip
  playing while the stream is on (406f40/427f30); a roll ends crouched with
  1200 ms crouch clocks (41fc19); an ongoing chase stops at 60% of attack
  range instead of 80% (406990, 58946c); idle fidgets idle_1..idle_4 play
  every 30-60 s for standing, waiting characters in view (42a970).
  Checked and not needed: AI modes 10 and 12 have no single-player entry in
  the original, and no shipped campaign level authors mode 5 (collecting;
  survey of levels1-3: authored modes 0/1/2/4 only).
- Guard infighting fixed (407fb0, 4081b3, console-checked Dec 18): a hit
  from a non-player attacker of the victim's own side no longer makes it
  retaliate; L6S3 elite fight: 50 crossfire hits ignored, 0 guard-on-guard
  targets. Was reported on screen by the user.
- Console AI runs Dec 18 (invincible test switch, --god / D:\crash-god.flag,
  test builds only): L15S4 mercs and L6S3 elites fought the full minute with
  no crash; elites sidestepped 21x and rolled 7x, shouted, fidgeted. Mercs and
  miner1 do not dodge, matching the original (merc class excluded, miner1
  authors no sidestep).
- Hold fire while relocating (405af0 tail, console-run Dec 18): in
  substate 1 (moving to the 401060 firing position, the port's tactical
  relocation) 401580 fires only for fire_outside_range classes (Tankbot,
  Meca Turret); humans now stop shooting while they run to a new spot.
  Rest of 405af0/406990 compared: lose-interest timer, chase hysteresis,
  crouch switching (incl. 0.95 player-aim reaction) and secondary fire
  were already ported.
- Dodge details: visibility uses the 30-frame sight sample, the same cadence
  as the original's cached sight bytes. The roll sets 3 of the original's 5
  clocks; the other two (entity 4d0 think delay, 4d4 call-for-help
  cooldown, 1200 ms) are read only outside attack mode and are not mapped.
- Vehicle AI (406cc0/4065d0/406820, written, not yet run): AI APC/Fighter/
  sub no longer track an unseen target. While it sees the target it drives
  at it as before; once sight is lost it heads for the last seen point, then
  after 0.75 s roams to random nav points 8-40 units away (ground vehicles
  within 4 units of height), a new one every 3-8 s or on arrival, until it
  sees the target again or its class blind time runs out. Routes now follow
  the nav graph (40ac90: direct when the way is clear, else 40b0d0/4cebd0 A*
  limited to attack range while approaching) and stop at the goal point
  instead of 0.75 of range. Port approximations: route height 2x the
  movement radius, direct check swept at half radius, arrival radii 2 (air)
  / 1.5 (ground). Console runs (L1S3, L7S3) never saw a hostile vehicle
  engage: the L1S3 APC starts friendly until its scripted event.
- Dodging (41f9f0, written, not yet run): on a combat repositioning route,
  moving mostly sideways to its facing, a non-merc character sidesteps
  (sidestep_left/right at walk speed) or rolls (roll_left/right at run speed)
  when the route goal is over 8.2 m away and it saw the target in the last
  half second; run speed returns when the route ends. Port differences: the
  roll does not leave the character crouched or start the original's
  1200 ms clocks (now added, see the sweep below); visibility comes from the
  blind-pursuit tracker.

Next:
- Movement and animation: largest unused functions under the character update
  are 47e8c0, 42a1d0, 46f7e0, 46f380, 4ffb50 (identify and port).
- Collision: compare the character sweep/step-up against 4a0840 and 49xxxx.

---

## Work items

### Driller
- Worst bite freeze 0.33 s → 0.25 s (December 12) → 0.10 s (December 17); typical bite 0.07 s.
- December 17: the new tunnel copies the old one instead of rebuilding every past bite, skips tunnel pieces a surface can't touch, and uses a faster memory copy. Host tests confirm the tunnel shape is unchanged.
- Next: spread the remaining carving (about 0.03 s) and relighting over several frames.
- The tunnel after loading a save is not yet seen (the test room can't quick-save).

### PS2 menus
- In: all menus drawn from PS2 art, Orbitron Bold text, PS2 menu sounds (December 12, not yet listened to).
- Left: a slot for the PS2 back-out sound (MMenu_Return_01); trace popup and options-row layouts from the PS2 code.

### Rail Driver
- Original wall-hit effect in (December 12). Left: character and vehicle hits.

### Multiplayer (details in `docs/MP-BOTS-PS2.md`)
- See a dropped item fade on screen (drawn, not yet caught in view).
- Rare game error in the bot animation update (The Lobby, The Badlands).
- Waste Disposal Plant bots stuck 7-10% at a 4 m wall on the PS2 route (same wall on the PS2 map).
- Find whether the PS2 has a no-progress route give-up; replace the port's 1 s give-up if so.
- PS2 route-start selection parked in `local/mp-sweep/ps2-route-start.patch` (full form untested).
- Check the PS2 arena maps against the PC maps the port uses.
- XEMU closed once 30 s into a Waterlogged run (re-run clean).

### Installer
- Builds the Xbox disc from the player's own PC game files and PS2 disc; ships only our code and the Orbitron font with its licence.

### Not yet seen on the console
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
