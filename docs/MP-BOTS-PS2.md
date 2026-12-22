# PS2 multiplayer (SLUS-20073), full trace

Traced 2026-11-02 from the PS2 executable (Ghidra project `local/ghidra-ps2`,
whole-program decompile `artifacts/analysis/ps2_slus20073/all.c`; EE-only
`lq/sq/por/paddub` patched to MIPS64 equivalents, `$gp` = 0x2b36f0,
non-returning-function discovery disabled). Addresses are PS2 virtual
addresses. Where Ghidra stops at an EE three-operand `mult` (encoded like
`mult` with a nonzero rd: rd = rs * rt), the routine was read from the
disassembly of `local/ps2-iso/SLUS_200.73.patched` (capstone, MIPS64).

Scope: every function that tests the multiplayer flag `2ac530` (about 100),
the match module (1db9d0..1ddf20), the bot roster (272f80..274c50) and the
code they call. Split-screen HUD layout and the second human player are noted
but not detailed; the Xbox has one human player for now.

The Xbox port status is in the last section.

## 1. Mode flags and options

- `2ac534` = multiplayer requested (set by the menu). Level start 165d20 calls
  1dbf20 when it is set; 1dbf20 sets `2ac530` = 1 (multiplayer on) and clears
  `2ac534`. Leaving (1657f0) clears `2ac530`.
- Options at 925490 (1ddaa0 stores, 1ddaf0 returns the block):
  +0 bots, +4 skill (0..3, also copied to the global difficulty `2abeec`),
  +8 kill limit, +0xc time limit in minutes, +0x10 start with gun.
  Defaults 1ddb20: 2 bots, skill 2, 15 kills, 15 minutes, start with gun.
- `2ab9e8` = number of human players (1 or 2); `2ac2b0`/`2ac2b4` the player
  records; `2ac2b8` their count.
- `ps2_multi.tbl` (TABLES.VPP): per arena `$Num bots: A B` (A = most bots in a
  player-vs-player game, B = most in a player-vs-bots game; 4 6 on most
  arenas, 5 6 on one, 0 0 on one). Characters the player can pick: screen
  name, picture, `$EntityType` and `$SkinName`: Miner Parker (miner2/parker),
  Envirosuit Parker (miner1/parker), Scientist Parker (parker_sci), Exec
  Parker (parker_suit), Miner (miner2), Envirosuit Miner (miner1 skin d),
  Ultor Guard 1/2 (guard1, skin c), Envirosuit Guard 1/2 (env_guard, skin b),
  Elite Guard 1/2 (elite, skin e), Riot Guard 1 (riot_guard).

## 2. Match start (1dbf20)

1. Multiplayer on; viewports set (1a5ba0: one player full screen, two players
   split top/bottom).
2. Each human player spawns (1dd930, below); a failure hangs (debug trap).
3. Time left `2ac54c` = minutes * 60 (`2ac550` = no time limit when 0);
   `2ac554` = no kill limit when the limit is 0; match-over `2ac548` = 0.
4. Player stats cleared (1a24a0, 1a6ba0: kills, deaths, etc. at player
   stats +0..+0x18).
5. All 16 roster slots' scores cleared (2740b0: +4..+0x1c).

Level creation (165d20) then runs 2740e0 (bots, section 4).

## 3. Level entities in multiplayer (177010)

While the level's entities are created, in multiplayer every entity whose
class mesh is a skinned character (class field +0x94 == 2, set by the
entity.tbl parser at 35349 for a `.vcm` V3D filename; `.vfx` is 3, other 1)
is created as class `miner1` instead of its authored class (1524e0 gets the
authored class index as an extra argument). Its authored fields still apply:
name, life/armour overrides, AI mode, flags, and its authored default
route: the record's waypoint list name -> +0x66c (17e050: index into the
level's named waypoint lists at 8115e0, stride 0x20c, -1 none) and its
method -> +0x670 (17e0e0: "Loop" 1, "Ping Pong" 2, else 0 one way); both
written only when the list name is not empty. The AI block sits at entity
+0x270, so these are AI +0x3fc/+0x400, read by AI mode 5 (12e420, from
the 130a40 switch on AI +0x1d0): with sub-state +0x204 == 4 and no path
in progress (+0x238 == 0) it starts following that list (156460). All 48
PS2 arena bot records (6 per arena, sections 0x30000 in the pack's .ent
files) have an empty list and "One way", so in a match +0x66c stays
"none" and no bot follows an authored route.

So every PS2 bot is the `miner1` model (Envirosuit Miner) with default skin,
holding the arena's authored weapon (m_ps201: Machine Pistol).

## 4. Bots

- 2740e0 (level start): walks the entity list; for each non-human entity
  (188c40 false), the first N (options +0) become bots via 273f70; the rest
  (up to 8 remembered) are destroyed (thunk 184850). Human entities get
  +0x12fc = -1.
- 273f30 clears the roster (0x1edcdd0, 16 x 0x54) and names the slots from
  293ba0: Myles, Willis, Tyler, Abraham, Lance, Jared, Benedict, Butch, Logan,
  Bryce, Tristan, Connor, Mason, Lucas, Sergio, Adrian.
- 273f70 (make bot): first free slot; +0 used, +0x20 entity, +4..+0x1c scores
  zeroed, entity +0x12fc = slot, entity +0x734 |= 0x100000 (bot flag),
  roster +0x24 = character 293be0[slot] (= slot, so bot i uses weapon
  preference row i), roster +0x28..+0x4c copy entity fields 444, 478, 66c
  (default route), 670 (route method), 6ec, 6f0, 43c, 664, 34 (life), 38
  (armour). Without
  "start with gun", 15d9a0 removes every weapon (0x2d slots) and sets the
  current weapon to none.
- Roster +4 kills, +8 kills of human players, +0xc deaths, +0x10 streak,
  +0x14 longest streak, +0x18 hits landed (1ca3c0), +0x50 name.

### Respawn (2748f0)

Called from the entity death path 148860 when the dead entity is not human
(188c40 false). Picks a bot point (274620), creates a new `miner1` named as
the bot (154340/1524e0), links it to the same roster slot, sets +0x204
affiliation = 3, restores the copied fields (444, 478, route 66c, method 670,
6ec, 6f0, 43c, 664) and the stored life/armour (+0x34/+0x38; the decompile
shows them written to the dead entity, most likely a register mix-up in the
decompile); bot flag set; without "start with gun" strips weapons
(15d9a0). The corpse stays (ordinary corpse handling). There is no delay:
the new bot exists at once.

### Respawn points (174040, 274280, 274620)

- Section 0x700 records: uid, position, orientation, name, one byte, team
  (int), three flags. Up to 32 points (0x40 bytes at 0x1edd320): +0x3c player
  1, +0x3d player 2, +0x3e bot.
- 274620(entity, out pos, out orient, player): candidates are points whose
  flag matches (player 1, player 2, or bot for a non-human entity) and whose
  nearest live entity (2744f0) is beyond 2.1, then 1.1, then 0.1 units; the
  first pass with candidates picks one at random. None: point 0.

## 5. Human player

- Spawn 1dd930: point via 274620 (player flag), entity created by 1a3000 with
  the class chosen in the character menu (player +0x18) and skin (+0x134,
  158ab0; single player forces `parker`), player flag +0x7c |= 8, given the
  12mm handgun (`2ac464`) with the default ammo 8f4930 (1a2e90/1a2f40).
  Respawn fade state reset (+0x6442c..+0x6443d).
- Death (148860 -> 1a5f00): player entity cleared; in multiplayer the 12mm
  handgun view model is reloaded (1afae0).
- Respawn input (1a51b0): with no entity, primary or secondary fire after more
  than 1.0 s since death starts the respawn (1dd8f0: sound 0x40, fade timer).
  1ddd90 fades to white (alpha up to 165) over 0.15 s, respawns (1dd930), then
  fades back over 0.5 s.
- Dead prompt 1ddc00: the screen darkens to 192/255 over the first second,
  then "Press %s to respawn" (string 1f4c87c with the button name 292560) at
  y 350 (175 in split screen).
- Run speed in multiplayer: the walk/run cap +7e4 is a fixed 8.0 (156980)
  instead of the class value.

## 6. Scoring (274c50, from the death path 14c570)

Skipped once the match is over. For the dead entity: a bot gains a death and
loses its streak (274250). Credit goes to the killer handle +0x12cc:
- killer == victim: bot loses a kill (274230); human: 1a6b40 (suicide).
- killer is a bot: kill and streak (2741f0, longest streak kept); +8 human
  kills when the victim is human (274240).
- killer is a human: 1a6af0 (kill), 1a6b80 when the victim is human.
Hits landed (1ca3c0): each hit on a character adds one to the shooter's
roster +0x18 (bot) or player stats +0x14 (human).

## 7. Match update (1dc1a0, every frame) and end

- Scores 1db9d0: every human and every bot score, sorted descending (9254b0,
  count 2ac558). Leader = the top score (1ddbb0); rank of a score = 1ddb60.
- Time: when not paused, time left -= frame time; below zero ends the match
  (unless no limit).
- Kill limit: any human or bot at or above the limit ends the match.
- Announcer (1dbb60 -> 26e210, flat 2D voice; lines loaded in 1dbc50 from
  28f510: 0 mp_ann_01, 1 _02, 2 _03, 3 _04, 4 _05, 5 _07, 6 _08, 7 _09,
  8 _10, 9 _11, 10 mp_ann_allyourbase):
  - leader score changes to limit-5 -> line 8 (mp_ann_10); to limit-1 ->
    line 9 (mp_ann_11);
  - under one minute left -> line 0 once; under 31 s -> line 1 once; under
    15 s -> mp_ann_03 once (26e180, the long countdown); under 11 s -> line 2
    once (when not already played);
  - match over -> line 4 (mp_ann_05), then after it: one player ranked first
    -> line 5 (mp_ann_07); two players: both first -> allyourbase, player 1
    first -> line 6, player 2 first -> line 7.
- Match over: players' weapons put away, zoom and scanner off.
- HUD while running: clock at bottom left (multi_hud_time.tga at (17,400),
  m:ss at (47,402) and right-aligned at 41); split screen draws the divider
  bars at y 0xde..0xe2.
- End screen: fades in over 0.7..1.0 s; per player: name (+0x144) at
  (240 or centred, 40), labels 1f4ce70/1f4ce74 at (240,62)/(240,84), kills
  at (340,62), "rank/total" (`%d/%d`, total = humans + bots) at (340,84);
  winner art (winner_trim.tga, winner_win.vbm) when ranked first. Continue
  prompt 1f4ce78 at y 350; the continue button (pad 0xe) fades out over 1 s,
  then leaves to the multiplayer menu (163b30 0xc). Pause/quit in a match
  also returns to that menu (1b2b20 case 0xc -> 0x1a).
- Debug roster list 274a80 (flag 2acd14): name, kills, deaths per bot.

## 8. Items

- Touch pickup 16c2f0: outside multiplayer only the human picks items up; in
  multiplayer any character (type 0) does (16cba0).
- 16cba0: skips items flagged +0x28c bit 0, entities in vehicles/turrets and
  pickups blocked by geometry; runs the item's handler (class +0x38, default
  16e0e0). A non-human picker runs 16cb00: a bot in AI mode 7 or 4 whose
  life and armour are both above 95% returns to fighting (133d80).
- Respawn: item +0x27c (ms; the level loader 178220 stores -1 for an authored
  0 and seconds * 1000 otherwise): negative = removed when taken; positive
  = hidden (189ff0) and shown again when the timer
  +0x280 expires (16ce10 checks every 100 ms, sound 1).
- Spin: in multiplayer, items whose class has flag 2 rotate 0.75*pi rad/s
  (16c5e0).
- Dropped items (+0x28c bit 8): every 1.5 s, if more than 2 (multiplayer) or
  6 (single player) exist, the oldest fades out over 1 s (16d000/16d080/
  16c560).
- Handlers: weapons/ammo 16d970 (adds to inventory 1327e0; a bot then picks
  its preferred usable weapon, 154a20 -> 12a700); health 16dfb0 and armour
  16de80 add the item amount, scaled by difficulty only outside multiplayer;
  envirosuit 16dde0.

## 9. Damage

- 1888d0: in multiplayer, damage from a non-human attacker is scaled by
  28e980[skill] = 0.5, 0.6, 0.8, 1.0 (single player scales damage *to* the
  player by 28e970 instead).
- Weapon damage (1ce890): weapons.tbl `$Damage:` has two values (single
  player +0xf0, multiplayer +0xf4; `$Alt Damage:` +0xf8/+0xfc). Multiplayer
  uses the second value; an AI shooter's damage is also multiplied by the
  weapon's +0x108 scale.
- Friendly rules: collision filter 18bd00 ignores the 0x4000 no-collide
  pairing in multiplayer and character-vs-type-1 contacts are off; same
  affiliation does not protect anyone (132fb0, 133d80).

## 10. Bot AI

There is no separate bot brain: bots run the ordinary AI with multiplayer
branches. The AI struct is entity +0x270; fields below are AI-relative
(mode +0x1d0, target +0x210, weapon +4, flags +0x484, route list +0x358,
route cursor +0x35c, route mode +0x364).

### Targets

- 129410 (target choice, called by 12b580 every 28e9b0[skill] = 600, 450,
  300, 200 ms): every other live, visible entity; distance to human players
  weighted by 1 - skill/5 in multiplayer; nearest passing the line-of-sight
  check wins. If no human was chosen and a previous target (+0x480) exists,
  it is kept 2 times in 3.
- 12b830: in multiplayer "no human players" means none of the two player
  records has an entity.
- Hit by an attacker 132fb0: in multiplayer a 1-in-3 chance to react to the
  attacker at once (1339e0); otherwise, above 25 life, 1 in 5 sets +0x484
  bit 0x1000000 (seek next update, 131ac0). Same affiliation never protects.
- 131b70: hit by someone other than the current target: 1 in (8 - skill)
  sets the seek bit 0x1000000.
- 1339e0 (react to attacker): single player switches to mode 7 (charge the
  attacker); multiplayer instead runs to a `health` route (12e3f0).
- 133d80 (resume fighting): in multiplayer allies are not alerted; mode 3.
- 12bbb0 (mode 2): multiplayer goes straight to mode 3; 132de0 turns mode 2
  into 3 and clears +0x484 bits 0x0f800000 on every mode change.

### Routes (named waypoint lists)

- PS2 arenas carry named lists in RFL section 0x10000 (m_ps201 has 20; the
  PC maps have none): `weapon...`, `ammo...`, `health...` and free names. They
  index the PS2 path nodes (section 0x20000).
- 12e2a0(ai, prefix): lists whose name starts with prefix (up to 32), one at
  random; 12e210 sets list, cursor 0, mode 0 (one way); 136900 plans a path to
  the list's current node (fails when the plan has fewer than 2 nodes); on
  success mode 4 and +0x484 |= 0x800008. Wrappers: 12e3e0 `ammo`, 12e3f0
  `health`, 12e400 any list, 12e410 `weapon`.
- Mode 4 (12eed0): while bit 0x800000 is set no new target is looked for.
- Node reached (12e520): next node; at the end of a one-way list in
  multiplayer, if any other live entity is within 3 units the cursor goes
  back to node 1 (walk the list again), else the bot resumes fighting its
  last target (133d80, mode 3, which clears the bit).
- 1373c0 (path step) in multiplayer re-runs target choice (12b580) and stops
  following when it fires.

### Attack update (12ffd0, mode 3, every frame)

In order:
1. Target gone: multiplayer roams at once (12f8e0 forced).
2. Multiplayer: unless +0x484 bit 0x2000000, 12f5f0 (1 in 64): move to the
   path point near the target whose straight route keeps farthest from the
   target (12f460 over the list 7aac40, 2abee4 points); on success sets
   0x2000008 and skips the rest of the frame; while 0x2000000 is set the move
   is stepped (1373c0) until done.
3. Multiplayer: when the target is visible (12fa00) and timer +0x180 fires,
   1 in 4 reacts as if hit (1339e0 -> `health` route).
4. Ordinary movement/attack positioning (12b310, 128f60, 136bb0).
5. 12f810: weapon record 8f41dc/8f4240 + weapon * 0x530 gives the ammo type
   and its maximum; below a third of it, 1 in 64 runs an `ammo` route.
6. 12f750: 1 in 4, then rank = position of the current weapon in the bot's
   preference row (12a5d0; -2 when absent): rank -2 runs a `weapon` route;
   rank >= 0 runs one when rand % (rank + 2) == 0.
7. 12f8e0: 1 in 64 roams any list.
8. Fire (12ae50/12adc0) in movement states 2, 3 and 0xb, the same frame.
   12ae50 in multiplayer also flags +0x6f4 bit 0x8000000 when the target is
   within 3 units (12f960, melee range).

Steps 5-7 are skipped while bit 0x800000 is set. The random function 25b740
is newlib `rand` (31-bit; disassembled: seed * 0x41c64e6d + 0x3039), so the
rates above are per frame. A bot therefore fights in short bursts: it fires
on the first attack frame and usually leaves for a route within a fraction of
a second, picking items up along the way.

### Weapon preference (12a5d0, 12a700, 12a680)

Rows 28e760, 8 weapons per row, row = bot slot:
0-1 Shotgun, Machine Pistol, Sniper Rifle, Assault Rifle, Flamethrower,
Rocket Launcher, rail_gun, 12mm handgun; 2 Sniper, rail, Assault, MP,
Shotgun, Rocket, Flame, 12mm; 3 Assault, MP, Flame, Shotgun, Rocket, Sniper,
rail, 12mm; 4 MP, Assault, Shotgun, rail, Rocket, Flame, Sniper, 12mm;
5 Shotgun, Assault, Flame, Rocket, MP, Sniper, rail, 12mm; 6 Assault, Sniper,
rail, Rocket, Shotgun, Flame, MP, 12mm; 7 Assault, Flame, Rocket, Shotgun,
rail, Sniper, MP, 12mm; 8 Flame, rail, Rocket, Assault, Sniper, Shotgun, MP,
12mm; 9-10 rail, Rocket, Flame, Assault, Sniper, Shotgun, MP, 12mm; 11 rail,
Shotgun, Rocket, Flame, Assault, Sniper, MP, 12mm; 12 Rocket, rail, Flame,
Assault, Sniper, Shotgun, MP, 12mm; 13-15 Rocket, rail, Shotgun, Flame,
Assault, Sniper, MP, 12mm.

12a700 (choose weapon; 1 in 8 unless forced): first weapon of the row the
bot owns (1327e0 inventory) with clip or reserve ammo (12a680); switches to
it. No usable weapon: forced retry. A bot with no weapon gets the 12mm
handgun (12a590). After any weapon pickup in multiplayer the choice is forced
(154a20).

### Other multiplayer branches

- 185e20: entities never sleep by distance in multiplayer (single player
  idles AI beyond 900 units of the player).
- 1d8fb0 (aim assist candidates): 100 units in multiplayer (30 single
  player), any affiliation.
- 137aa0 (path step): in multiplayer, at each node reached, 1 in 2 flips the
  walker's +0x6f4 bit 8 (= AI +0x484 bit 8), which 1373c0 uses to face the
  target (bit set) or the path (bit clear) while walking.
- Movement animation (149cd0/149830): an armed fighting entity (149160) uses
  attack_stand/attack_walk/attack_run, and multiplayer always picks
  attack_walk/attack_run (3, 5); otherwise stand/walk/run (0, 2, 4). Walk or
  run follows the speed mode +0x7e8 (156980: 0 walk at class +0x50 * +0x54,
  1 run; in multiplayer the run maximum is 8.0, 2ab7bc). 12e210 starts a
  route running for bots (+0x734 bit 0x100000, set by 273f70/2748f0) and
  walking otherwise; 133d80 resumes fighting running.
  Port: scene_mp_locomotion_state, scene_mp_bot_speed, scene_mp_face_target.
- 149830/149cd0: multiplayer forces the movement animation set (3, 5).
- 176590: multiplayer traps (hangs) on malformed authored objects (debug).

## 11. Not traced

- Split-screen HUD/viewmodel offsets (1a9c20, 1abd00, 1acc70, 1af170,
  160f40 multiplayer parts) and the second player's controls.

## 12. Xbox port status (2026-11-02)

In (scene_mp.inc, main.c): arenas with PS2 path, bot and route data; bot
count, roster and names; bots created as `miner1` (skinned-character classes
swapped as in 177010, authored weapon kept; scene_mp_bot_seeds); held guns
shown after a bot respawns (the drop record of its previous life no longer
hides the live gun); bot and player respawn points; scoring; kill and
time limits; respawn on Fire; results screen; route picking and the
target-lost roam; the kill-limit announcer lines (but keyed to the player's
score, not the leader's).

Differs from the PS2 or missing:
1. Bot skin: `miner1` uses its default skin as on the PS2 (no change).
2. Respawn: as on the PS2 the bot is back the moment its corpse forms and the
   corpse stays (it fades by the ordinary corpse rules). Port mechanism: the
   corpse's model moves to a spare model owner (multiplayer adds one per
   corpse slot) and the bot's slot is restored and registered again, rather
   than a new entity being created. Respawned bots keep their authored
   affiliation (PS2: 3).
3. Combat timing: ported. Multiplayer bots look for targets every 600, 450,
   300 or 200 ms by skill (12b580 / 28e9b0) and fire on the first frame they
   face the target (no half-second wait; scene_mp_first_shot). The PS2 facing
   test in 12a960 (12ac60: dot of the bot's facing +0x71c and the unit
   direction to the target below 0.9 refuses the shot) is close to the
   port's 30-degree horizontal cone, which is kept.
   Fighting on a route: ported. The PS2 path step 1373c0 in multiplayer
   runs 12b580 each step: the target choice on its skill timer (setting
   +0x484 bit 8 when the target is seen; entity +0x6f4 is the same word) and
   then 12ae50, the ordinary fire, on the current target; it stops following
   only when 12ae50 returns 1 (melee range). While the bot has a target
   (+0x6f4 bit 8, entity +0x480 = AI +0x210) it faces it as it walks (138e60
   with the target's position), so the fire check passes. Port: a weapon
   or roam route keeps the bot's target (scene_mp_route), multiplayer bots
   may acquire targets on a route (campaign_enemy_mode_admits), and the
   route steering faces the target (scene_mp_route_aim, as tactical routes
   do). Attack-update steps 6 and 7 (weapon seek, 1-in-64 roam) are now on
   (`SCENE_MP_WEAPON_SEEK` 1). dm01, 4 bots, 150 s: 434 bot shots and 25 bot
   kills with 22 weapon and 39 roam routes (207 and 13 with the seeks off;
   38 and 2 with them on before route fighting). Steps 2 and 3 and the hit
   reaction's `health` route have since been ported (scene_mp_route_tick,
   scene_mp_hit). Close-range stop (December 19, scene_mp_fire_check):
   after 12a960 allows a shot and 154a20 fires, 12ae50 calls 12f960 in
   multiplayer; with the target under 3.0 (1fb9b0, plain distance; 18a870
   excludes the player's own entity) it sets +0x484 0x08000000 and returns
   1, which ends route following (1373c0). 131c10 (from 132080) then clears
   the bit and runs the forced step-away 12f5f0(1). Port: "allowed to shoot"
   is the target seen this update; the step-away is the marked one.
4. Items: bots pick up health, armour, weapons and ammo (scene_mp_pickups.inc:
   16dfb0/16de80 class-maximum rule, 16d970 inventory add, then the forced
   12a700 preferred-weapon choice; 16cb00 back to fighting above 95%). dm01,
   4 bots, 150 s: 2 health, 5 armour and 18 weapon/ammo pickups, 1 weapon
   switch; 527 bot shots and 34 bot kills (434 and 25 before). Port touch
   test is the player's 2-unit radius; remote charges and the riot shield are
   left to the player; the unforced 1-in-8 weapon choice inside 12a960 and
   pickup sounds are not ported. Items respawn and spin in multiplayer
   (scene_mp_pickups.inc): the authored seconds (178220 turns 0 into -1, else
   seconds * 1000 ms) hide a taken item until the timer runs out; items
   with items.tbl `spins_in_multi` (flag bit 2) turn 0.75 * pi rad/s about
   the vertical. dm01, 150 s: 80 items reappeared, 46 spinning at the end,
   75 bot weapon/ammo pickups and 12 bot weapon switches; two captures half
   a second apart show a spinning item turned. Reappear sound and the
   dropped-item cap are not ported.
5. Damage: bot damage is not scaled by skill; multiplayer weapon damage
   values are not used.
6. Player: no character choice (always the single-player Parker), the run
   speed cap is not 8.0, no respawn fade or "Press Fire to respawn" prompt,
   1 s respawn delay not enforced.
7. Announcer: only the kill-limit lines, keyed to the player; time callouts,
   match-over and winner lines missing.
8. End screen: the port shows its own results list, not the PS2 layout
   (rank/total, winner art, continue fade).
9. Bot weapon choice: the forced choice after a pickup is ported, and the
   unforced one (December 19, scene_mp_fire_check): 12a960 calls 12a700
   with a1 0 once its target is seen; that returns unless rand & 7 == 0,
   then scans the bot's row like the forced choice (owned, 132a10; ammo,
   12a680) and falls back to the forced call when nothing is usable. The
   hits-landed stat is not ported.
10. No-progress route give-up: the PS2 has none. 1373c0 checks only its
   hold timer (+0x134, set with a facing at +0x138) and 137aa0's node
   reached; 137aa0 only sets end-of-route waits (1ff980), it never tests a
   timer. The port's give-up after 60 blocked movement frames stays, as
   port practice.

### Port stand-ins to replace with PS2 behaviour (audit, 2026-11-02)

Rule: every multiplayer behaviour comes from the PS2 code; port inventions
are removed or replaced. Status after the overnight pass (2026-11-03):

Done (now from the PS2 code):
- Random numbers: PS2 rand 25b740 (seed * 0x41c64e6d + 0x3039, low 31
  bits), seeded at level start from the port's update count since boot
  (PS2 282380: frames since boot); chance tests use the PS2 comparisons
  (rand < 0x2aaaaaaa for 1 in 3, < 0x1fffffff for 1 in 4, < 0x1ffffff for
  1 in 64, & 0x3f). Port note: the PS2 shares one sequence with every
  system; the port's multiplayer draws have their own.
- No idle mode: without a target a bot roams a random list at once
  (12ffd0 step 1 -> 12f8e0 forced; 12bbb0 turns mode 2 into 3 in
  multiplayer); an arena without lists leaves it standing. The port's
  interruptible "idle walk" and the nearest-to-player seek are removed.
- Attack-update steps 5-7: ammo route (12f810: reserve of the weapon's ammo
  type below a third of its maximum, rand < 0x1ffffff), weapon route
  (12f750), roam (12f8e0), in PS2 order.
- Pickups: physics touch (item sphere 0.25 against the character's
  collision spheres; 16c760, 189d50 -> 16c2f0), line of sight from the item
  to the picker's eye (194fd0), no_pickup flag; every item the default
  handler serves (remote charges and the riot shield included), envirosuit
  (16dde0: armour to the class maximum); pickup sound for any picker;
  reappear sound 1; respawn timers checked when more than 99 ms passed
  (16ce10). Port note: the doctor uniform's handler is not traced, so bots
  leave it; sound slots 1 and 0x40 assume the PC sounds.tbl order.
- Fire facing: 12a960's 0.9 dot of the full eye facing replaces the port's
  30-degree horizontal cone in multiplayer.
- Damage: weapons use the PS2 weapons.tbl's second `$Damage:` /
  `$Alt Damage:` value (1ce890), read from the player's PS2 disc into
  ps2menu.vpp (ps2_damage.txt, tools/build_ps2_menu_pack.py); the PC
  `$Damage Multi:` is only a fallback without the pack. The PS2 values
  differ a lot from the PC ones (12mm 40 vs 25, rail 2550 vs 587, heavy
  machine gun 100 vs 45). Damage from bots is scaled by 28e980[skill] =
  0.5, 0.6, 0.8, 1.0 (1888d0); the single-player 28e970 scale to the player
  is off in multiplayer.
- Announcer: leader score (1ddbb0) for lines 8/9; time callouts in the last
  minute (line 0, under 31 s line 1, both waiting for other lines; under
  11 s line 2); match over line 4 stopping others, then the winner line 5
  queued until line 4 ends when the human ranks first (1dc1a0, 1dbb60).
- Player: respawn on primary or secondary fire more than 1 s after death,
  sound 0x40, fade to white (alpha 165) over 0.15 s, respawn, fade back over
  0.5 s (1a51b0, 1dd8f0, 1ddd90); run maximum 8.0 (156980).
- Movement: bots run at 8.0 with attack_run/attack_stand while fighting
  (149cd0/149830), face the target on a route only while the facing bit is
  set (12b580, flipped 1 in 2 per node by 137aa0).
- Game clock: each update covers the real time owed (PS2 1fd9e0 frame time)
  instead of dropping it; port cap 2/60 s per update (several port weapon
  updates reject steps above 0.05 s; the PS2 cap is 0.25 s).

- Target choice (129410 on the 12b580 skill timer) replaces the port's
  single-player sight and opposed acquisition for multiplayer bots: range
  25, human distance weighted by 1 - skill/5, hostility table 28e750
  [0,0,1,1 / 0,0,0,0 / 1,0,0,1 / 1,1,1,1] on friendliness plus the
  attacker list (+0x3d4, filled from hits), field of view from the
  instance FOV (128eb0, +0x764 = cos(FOV/2), 177010), line of sight to the
  candidate's eye from the body origin or eye alternately (194fd0), keep the
  previous target when rand % 3 != 0 and no human was chosen; a found
  target replaces the current one, none found leaves it. The player is
  friendliness 2 (PS2 1a2fb0), so the arena bots (0) start hostile to the
  player but not to each other; respawned bots take 3 (2748f0), hostile to
  everyone. The facing bit comes from this scan seeing a target (12b580).
  Port note: the stealth/hidden-player and mode 0xb clauses are left out.
- Dropped-item cap (16d000/16d080): every 1.5 s, more than 2 drops starts
  the oldest's 1 s fade, then it is removed. Port note: the fade is not
  drawn (the drop draw has no alpha); one drop record per bot.

- Step-away start node: 138b30 -> 138500 (node the bot stands in, else
  the best edge pair, taking the later of the pair as 138b30 passes one
  address for both, else the nearest node within 25 seen with a 2.5
  sweep), via the port's same PC routine rf_entity_navigation_select,
  mode 1. Port note: the second node +0x5c0 is not kept; no fallback to
  other candidates when the best cannot be planned.
- Hit reaction's 1-in-4 `health` branch: a humanoid (class flag 0x20000,
  15a3b0) whose weapon is not melee-only (134100: weapon record +0x244 bit
  0x20 `melee`, no secondary) runs a `health` route when rand & 3 == 0.
- Movement animation state every frame (149cd0): stand while not moving,
  else walk or run by the speed mode, the attack set while fighting
  (multiplayer 149830). Port note: "not moving" is the body not having
  moved in the last update (PS2: velocity +0x634 exactly zero).

- Attack-update step 3 (12ffd0): target out of attack range (12fa00:
  distance over 132b10 -> 12a520's range: the authored combat range
  override, else the weapon's AI attack range +0x4f4, 0.5 without a
  weapon) with timer +0x180 expired (12b310 sets it 500 ms ahead while the
  target is in range; 1ffa60 treats an unset timer as not expired) and
  rand < 0x1fffffff -> `health` route. Port note: 12fa00's not-seen clause
  (timer +0x188), its 3-unit allowance for one target flag, the 1.5 range
  factor and 12b310's zero reset for AI movement sub-state +0x204 are left
  out (the port does not track that sub-state). Full 12fa00: false when
  ai +0x3f4 is 2, 154410 (entity +0x12b0 vehicle flag 8, or +0x734 0x100),
  134310 (timer +0x1c4 set and not expired) or 15a0d0 (+0x734 0x400);
  false without a target (+0x210); distance eye-to-target, flat (target Y
  = own) when the AI mode +0x77c is 162fc0(1) and +0x204 is 3; minus 3
  when the target's class flag +0x714 0x400 is set (15a1e0); range from
  132b10, x1.5 when +0x204 is 2; out of range -> 1; in range -> 1 only
  when the sight flags +0x1ec and +0x1ed are both clear and timer +0x188
  has expired (the not-seen clause). Ported (scene_mp.inc step 3): the
  12b310 sight tick every 200-400 ms with two sight rays (body, eye) from
  the bot's eye, last-seen and the 500 ms in-range timer on sight, the
  2-5 s lost-sight timer (12ffd0), the 3-unit allowance from the target's
  class flag 0x400 (the human's from its menu character), and the
  not-seen clause. Left out: 1953e0's swept sphere (a ray here), the
  halved tick for weapon flag +0x248 8, and the +0x204 movement-sub-state
  terms (1.5 range factor, flat distance), which the port does not track.
- Announcer at match end: checked on XEMU (dm02, 60 s limit): the time
  lines start at 60/30/10 s, then the match-over line 4 starts and is seen
  playing on the device, then the winner line 5 (rf_scene_mp_line_trace).
- Dropped-item fade drawing: ported. The fading drop (16d080, alpha +0x284
  1 -> 0 over 1 s) is emitted with the renderer's faded vertex-lit tag
  (RF_PREVIEW_FADE_TAG | alpha), skipping the opaque retained-draw cache.
  Drawn up to 22 times per XEMU match (rf_scene_mp_fade_draw); a fading
  drop in clear view has not been captured yet.
- Accuracy: the flamethrower's primary fire (14fbb0 flame stream) returns
  before the round path, so it never counts shots or hits on the PS2 (the
  port matches). Piercing rounds count a hit per body struck (1ca3c0 per
  impact): added on the player's handheld penetration path and the bots'
  actor penetration path.
- Unforced weapon choice: 12a960 (each fire attempt) calls 12a700(ai, 0),
  which reruns the preferred-weapon choice when rand & 7 == 0. Ported at
  the bots' fire step (scene.c, before the facing test).
- Grenade too close: 12ae50 (run by the route step 1373c0) switches a bot
  holding grenades (2ac470) whose target is under 4 to its class default
  primary (154860; miner1 "12mm handgun") and returns 1, ending the route.
  Ported (scene_mp_route_tick); 12ae50's earlier gates are not mapped. The
  class melee switch at its top (class +0x90) does not apply to miner1 (no
  melee weapon in entity.tbl).
- Attack sub-state +0x204 (12ffd0, multiplayer path), ported for bots not
  on a route (scene_mp_attack_move, scene_mp_moving_holds_fire): 0 none,
  1 moving to the target (136bb0 route to its position), 2 attacking, 3
  attacking in melee (134100), 0xb special (not reached by bots). In
  range (12fa00) a moving bot stops (1373a0) and attacks; out of range
  with +0x180 expired it moves; 12fa00 uses 1.5x the range in state 2;
  12b310 zeroes +0x180 on sight in state 3. Bots fire in states 2, 3, 0xb,
  or 1 with class flag 0x8000000 (fire_outside_range); a route (1373c0)
  fights anyway. Replaces the port's PC chase rule for multiplayer bots.
  The 12e8e0 / 12ec20 state handlers and the +0x184 / +0x44c timers run in
  single player only (2ac530 clear). Left out: 12fa00's flat distance for
  state 3 with AI mode 162fc0(1) (that mode is not set for bots).
- Sight sweep (1953e0): a sphere of max(target +0x78, own +0x78) + 0.1
  swept through the static world and every mover, with the external mask
  translated as 499190 (0x27 -> 0x460, 0x21 -> 0x400; scene_mp_sight_sweep).
- Alternate fire: AI fire 154a20(e, 1, alt, 0) forces alt only for a class
  with flag 0x20 "alt_fire" (miner1 has none) and for one weapon of the
  human; 155ee0 is the secondary weapon (+0x278), not alt fire. So
  multiplayer bots never alt-fire and the AI alt spread (+0xe4/+0xe8) has
  no reader in a match.
- PLAYER NAME (state 0x17, reached from "Player vs. Bots" 1e3d10): ported
  (main.c player_ps2_name, ps2_frontend.c rf_xbox_ps2_draw_mp_name); the
  name replaces "PLAYER" on the HUD, end screen and MP STATS. The PS2 keeps
  names in players.cfg on the memory card (1a8450); the port keeps it for
  the session only.
- CHARACTER (0x18), ENVIRONMENT (0x16) and MP OPTIONS (0x15): ported as
  separate screens after PLAYER NAME (main.c player_ps2_multi,
  ps2_frontend.c draw_mp_character / draw_mp_environment /
  draw_mp_options), each fading in over 120 ms with Y (triangle) stepping
  back. CHARACTER (26d150 -> 26ca40, x0 0x90 for one human; input 26c880):
  name, picture in a three-colour frame, name box with arrows, cross on to
  ENVIRONMENT. ENVIRONMENT (26ac00; input 26a970): picture, name box,
  description at (415,109) wrapped at 200 pixels as 26b0e0/211cc0 do, read
  with `$Num bots` from the pack's ps2_multi.tbl `#Levels`. MP OPTIONS
  (1ec530, ctor 2a8ca0, input 1ebeb0, one-human list 290fe0): rows
  Number of Bots / Skill Level / Kill Limit / Time Limit at y 112/132/162/
  182 (label right-aligned on 286, value at 345), then "Player 1 Options"
  (the port's options menu) and START GAME centred on 300 at y 272/312.
  Lists: bots 0..`$Num bots` (aba78 = B + 1, at most 7), skill "<no bots>"
  /Easy/Medium/Hard/Impossible (values 0,0,1,2,3), kills <no limit>/5..50
  in fives, time 1/5/10/15/20/25/30 minutes; Skill is skipped and shows
  "<no bots>" with no bots, its entry kept aside and restored (1ec530).
  Right or cross steps a row's value, left steps back (1e3750). The port's
  earlier lists (kills 10/15/20/25/30/40/50, time with "<no limit>" and 50)
  were not the PS2's.
- The human's model: the menu character's class and skin are loaded for
  the player body (scene.c, fallback miner1; form 0 audio and physics rows
  for non-Parker classes).
- Dropped-item fade seen on XEMU (bot-pilot hold): a drop about 4 m away at
  alpha 75, paler with the floor showing through (red damage tint).
- Sight rays (12b310 -> 1953e0): mask 0x27, 0x21 with no_fire_through,
  passed to the port's ray (same engine flag encoding); 1953e0's sphere
  radius (max of both radii + 0.1) is not applied.
- Route node reached (137aa0 -> 136140), ported for multiplayer bots
  (scene_mp_node_reached): within 0.3 of the node, or the bot (radius and
  height +0x6e4/+0x6e8) fully inside the node's radius and height band;
  137aa0's larger state-dependent thresholds are not mapped. On The
  Badlands (XEMU, same seed) it cut the stuck samples from 153 to 39 and
  raised bot shots from 304 to 794.
- Bot sweep, 2026-11-03 (console, all 8 arenas, 5 minutes, 4 bots; harness
  array rf_scene_mp_bot_debug): no crash and no AI failure anywhere, bots
  died and respawned throughout. Two faults:
  1. A bot with a planned path (four-node window) stops partway and never
     moves again; most such stops are toward a node 1-4 m higher (stairs,
     ramps, ledges). The nodes carry no flags (every PS2 node's flag bytes
     are 0), so this is the port's movement, not a PS2 jump node.
  2. A bot whose route has no reachable path (planner finds none) retries
     every second forever (Waterlogged: all four bots for most of the
     match). 136900 refuses such a route on the PS2 (fewer than 2 plan
     nodes), so it should not start.
  The test pilot follows a bot, so it stalls with it; that is not a fault.
- Movement fixes, 2026-11-05 (multiplayer bots only; port practice except
  the first): (1) a route whose path cannot be planned is dropped (12e210
  -> 136900 refuses it on the PS2); (2) a step still blocked by ground or
  an edge below the body's centre is retried raised by the body's
  navigation radius; (3) a route blocked by the player's or another bot's
  body is dropped, so the attack update turns and fires (bots had stood
  against the player facing along their route, failing the aim check);
  (4) a route blocked for 60 movement frames in a row is dropped. Stuck
  time on the XEMU sweep fell from 30-90% to 0-4% (14% on Waste Disposal
  Plant, where bots below the walkway walk at nodes on it). (5) Route
  endpoint selection for a multiplayer bot ignores nodes more than 2 above
  it (campaign_route_visible); Waste Disposal Plant fell to 7%. What is left
  there is map data: PS2 dm03 nav node 12 (-214.8,-38,-79.9) links to node
  14 (-227,-35,-80) across a trench (floor -40, x -225..-217) that ends in
  a 4 m wall under node 14. PS2 m_ps203 has the same geometry there (49 of
  49 PS2 vertices in the area match PC dm03; about 80% of all vertices match
  map-wide), no push region is near (they sit in the sludge channel, x -199
  to -207), and PS2 bots do not jump on routes (they jump only when hit and
  marked to step away, 131ac0 -> 1581f0). So the link cannot be climbed on
  either version. (6) Endpoint selection now rejects nodes more than 2 above
  the point in all three tests (contained, pair, far fallback;
  rf_entity_navigation_select_limited), replacing (5), which had tested the
  far-fallback callback's arguments the wrong way round. Waste Disposal
  Plant 7-10% stuck, Installation XJ5 3%, Hangar 18 1%.
- Upper-body lean switch-offs not mapped, none possible for multiplayer
  bots: movement states 0xd/0xf (set while attached to a host object,
  159ec0: vehicle or turret), AI modes 1/5 (15a310), carried object
  (+0x680), hidden (+0x734 bit 1), scripted animation (157fa0), vehicle
  seat (15b3e0).
- Sight tick interval (12b310): halved for weapons with Flags2
  no_fire_through (+0x248 bit 8: rocket launcher, grenade, flamethrower,
  remote charge, riot stick, riot shield, shoulder cannon); those also
  use ray mask 0x21 instead of 0x27 (the port's sight ray has no mask).
- Step-away fallback (12f5f0): when the best point cannot be routed
  (136bb0), each candidate node is tried in list order. Port: route start
  sets the mode and the path is planned later, so the fallback runs only
  when the start itself refuses.
- Not applicable in the port's multiplayer: the doctor uniform (no arena
  has one), the hidden-player and AI-mode 0xb clauses of the target choice
  (never set in a match), and one random sequence shared with every system
  (the port's other systems are PC reconstructions with their own draws,
  so a shared sequence would not reproduce the PS2's order).
- "Not moving" (149cd0, velocity +0x634 exactly zero): the port moves bots
  by position, so "did not move since the last update" is the same test.
- Respawn sound 0x40: the PS2 sounds.tbl's respawn.wav (SND_RESPAWN); the
  PC table has Flag_Pickup.wav there. The disc's respawn.vse (SPU ADPCM)
  is decoded into ps2menu.vpp and played from it. Sound 1 matches.
- Frame time: the clock keeps up to 0.25 s of debt (1fd9e0) in 2/60 steps.
- Multiplayer weapon values (1c6e10, run at match start): every weapon
  takes the second value of $Max Ammo (+0x240), $AI Attack Range (+0x4f4),
  $Clip Size (+0x80), $Spread Degrees, $Alt Spread Degrees, $AI Spread
  Degrees, $AI Alt Spread Degrees and $AI Damage Scale (+0x108). They come
  from the PS2 weapons.tbl in ps2_damage.txt and are applied to the port's
  primary definitions and supply table (scene_mp_weapon_damage,
  scene_mp_weapon_supply). Port note: AI alt spread has no port field.

- End screen (1dc1a0, one player): over the game picture (captured at
  full brightness, full width), "GAME OVER" (PS2 strings.tbl 8) centred at
  y 213 with alpha clamp((t - 0.7)/0.3) * 150; the player block at the same
  level (name at x min(320 - w/2, 240) y 40, "Kills:" / "Rank:" (384, 385)
  at x 240 y 62/84, kills and "rank/total" at x 340); "Press %s to
  continue." (386; Xbox A for the PS2 glyph 0xad) at y 350, rising over
  0.5 s once no announcer line plays (2ac560); continue when full, then a
  1 s fade out and the session ends. Port notes: text colours (2ac114,
  2ac5c8, 2ac10c) are set at run time from untraced data, so white is
  used; the name is "PLAYER"; the winner art: see section 12; the tester build
  returns to the main menu, the PS2 to its multiplayer menu (163b30 0xc);
  replays continue 1 s after the prompt is full. The section 7 notes
  attributing the HUD text block (1691a0: health/armour, name, kills,
  rank) to the end screen were wrong: 1691a0 is the in-match HUD.
- Ported: the dead prompt (1ddc00) and the in-match HUD block (1691a0, in
  place of the single-player health display, 169980 else-branch): icon
  multi_hud_health_ammo.tga at (17,21), health (at least 1) and armour
  centred on x 34 at y 22/43 in smallfont.vf, then the name at (17,97),
  "Kills:" (384) at (17,116) with the count at (88,116), "Rank:" (385) at
  (17,135) with "%d/%d" at (88,135), standard font, colour (220,220,220);
  plus the bottom-left clock with a time limit. These load as a small
  separate picture set for the match. smallfont.vf is a version 0 VFNT
  (40-byte header, 0..14 coverage, no palette), read as the PC reader in
  menu_assets.c does. Checked on XEMU (dm02, 4 bots).
- Colours, from the static constructor 2a54e0 (205ce0 r,g,b,a; the menu
  colours come from 2a7b00): 2ac10c (255,255,0,180) for the continue and
  respawn prompts (alpha 180 * level), 2ac114 (0,255,0,105) for "GAME
  OVER" (alpha replaced by level*150*fade), the HUD health/armour numbers
  and the clock. These globals sit in small data ($gp 0x2b36f0). The
  continue prompt is drawn only until continue is pressed (1dc1a0 skips
  the prompt branch once 2ac540 is set). Ported.
- After the end screen (ported): 163b30(0xc) leaves the game;
  state 0xc's entry (1b2b20) goes to state 0x1a when 2ac530 (set at match
  start, 1dbf20) is on, else the main menu (2). State 0x1a is the MP STATS
  screen:
  - Rows (239700): every human (2ac2b0[], name +0x144, stats at +0x2c),
    then every used bot (1edcdd0, stride 0x54, name [0x14]); per row a
    0x34 record at aa5070: name[0x20], longest spree +0x20, accuracy +0x24
    (hits / shots, clamped to 1, 0 without shots), kills +0x28, player
    kills +0x2c, deaths +0x30. Sorted by kills, high first (239220:
    exchange when a later row has more).
  - Human counters (+0x2c): kills +0 (1a6af0, also streak +0x10, longest
    +0xc = max), suicide kills-1 (1a6b40), deaths +8 and streak 0 (1a6b60),
    hits +0x14 (1ca3c0: the round struck an entity that is not the
    shooter), shots +0x18 (1ccef0: one per round created). Bots: the same
    in the roster record, hits [6] (+0x18) and shots [7] (+0x1c).
  - Draw (2399a0), fading in with the front-end fade (1e22e0): "MP STATS"
    (66) at (287,58), colour 2ac5d0, title font; headers in 2ac5c8 at
    y 147: "Player" (67) x 44, "Kills" (68) x 268, "Deaths" (69) x 330,
    "Longest" / "Killing Spree" (415/416) at (418,130) / (403,147),
    "Accuracy" (71) x 522 (one human; two humans shift these and add
    "Player"/"Kills" 417/418). Rows from y 174, 18 apart, standard font:
    name at x 44, kills centred 281, deaths 354, longest 446, accuracy
    "%5.1f %%" centred 558; the first row in 2ac5cc (selected colour), the
    rest 2ac5c8; with more than two rows, every other row on a black bar
    (34, y-1, 581x17) at alpha 32*level. "Elapsed time: %s:%s:%s" (419,
    h:mm:ss of 80d80c) centred at y 320. Choices (white): "%s Continue"
    (72, cross 0xad) at (135,372), "%s Replay Level" (73, circle 0xb0) at
    (355,372), "%s Return to Main Menu" (74, square 0xae) at (190,397).
  - Input (239570): cross -> MP OPTIONS (state 0x15, 1ec530, the
    multiplayer setup); circle -> replay the level (2ac534 = 1, state 4);
    square -> main menu (239560; with two humans a "PLAYER 2" settings
    lost confirmation first).
  - Port: rows are taken when the end screen closes (rf_scene_mp_stats) and
    the screen opens with the front end (tester builds; replays end the
    session). Xbox A / B / X stand for cross / circle / square. Shots are
    counted where the port creates a round (player pellets, rockets,
    sniper/rail; bot rounds and rockets), hits where a round strikes the
    player or a bot (hitscan, sniper/rail actors, rocket direct hits). Not
    counted: flamethrower streams and the piercing (handheld penetration)
    path. The setup values persist between matches; Continue opens MP
    OPTIONS with them, Replay Level restarts the same arena and rules.
    message.vf (headers) is loaded with its three kerning pairs unapplied.
    Layout checked with the preview build (sample rows); the live screen
    needs a tester session.

Still open (PS2 behaviour traced or located, not ported):
1. Upper-body aim (151110 -> 150c30, traced): while 14f210 holds (target
   present, at least 1.0 higher or lower, weapon not the riot shield, and
   more), the eye facing (+0x71c) is taken into the entity frame (+0x48)
   and each spine bone's frame (class +0x1028, +0x102c; 1fb210 rows dot);
   the pitch atan2(y, z) is halved for the first bone, used whole for the
   second, each clamped to -0.785..0.45 rad, and applied as a bone override
   (basis rotated about the bone's X axis by 1f86f0 -> 1fbba0, weight
   ramping 0..1 over 0.75 s, entry +0x1394/+0x13b8/+0x13bc), the same
   override the port's rf_model_override_pose applies. Ported for bots
   (scene_mp_aim_tick): spine bones from rf_model_death_bones (the PC
   424e47 lookup, same rule), weight ramp, both pitches and clamps, the
   basis turned about the bone's right axis with forward toward the target
   (the only direction under which the bot aims at its target). Not mapped:
   the movement-state 0xd/0xf, AI-mode, carried-object, hidden,
   scripted-animation and vehicle-seat tests. Bots render normally in XEMU
   captures (dm01, dm02). The angle is measured in the animated frame:
   the turn applied last update (weight * angle about the bone's right
   axis) is undone first, so the clamps bound the total lean (measuring
   from the already-turned frame let the bone keep turning). Seen on XEMU
   (bot-pilot match, harness hold): a bot 6 m away leaning 0.157 rad,
   bodies normal; and a bot about 5 m away leaning 0.201 rad while running,
   the torso tilted back over its legs as it aims up. Further trace: 1fbba0 only moves a point through a frame change
   (v - pivot, by M, by 1f7530(0,0), by M transposed, + pivot); the angle's
   direction is set before it (1f86f0). The two spine bones (+0x1028,
   +0x102c) are the first two skeleton bones whose names contain "spine"
   (25c708 substring, 15xxxx at all.c line 38300), ordered so +0x102c is
   the child of +0x1028; +0x1030 is the bone named by 295f18. 14f210
   (single player) also requires a target (+0x480), not moving faster than
   0.1 with state 0xd, not in states 0xd/0xf, a weapon (+0x274), the
   target at least 1.0 higher or lower, weapon not 2ac474, then 159aa0,
   18a2a0, 156370 and 15a3b0 (humanoid). Port needs: a per-bone override
   setter built from the previous frame's bone matrix, the spine lookup,
   and an on-screen check of a bot aiming at a height difference.
2. Player: character choice from the menu. Traced: ps2_multi.tbl
   #Characters gives each choice an $EntityType and $SkinName (Miner Parker
   miner2/parker, Envirosuit Parker miner1/parker, Scientist Parker
   parker_sci, Exec Parker parker_suit, Miner miner2, Envirosuit Miner
   miner1/d, Ultor Guard guard1 default/c, ...); 1dd930 spawns the human
   with that class (+0x18) and skin (+0x134). In entity.tbl these classes
   share Life 100, Max Vel 6.0 (the human's run cap is the fixed 8.0 in
   multiplayer) and Mass 100; they differ in Envirosuit (no air hazards in
   the arenas) and Max Rot Vel (not used for the human's input turning).
   With one human and no third-person or corpse view of the player, the
   choice has no visible or gameplay effect in the port; it matters with
   split screen (the other player sees the model). Ported as data: the menu
   choice sets rf_scene_mp_player_class / rf_scene_mp_player_skin, the
   class's entity.tbl flags are read at match start (used by the bots'
   3-unit allowance); the model and skin are not drawn.

Ported since:
- Respawn loadout (1dd930 -> 1a31a8..1a31d4): 1a2e90(entity, handgun
  2ac464, max ammo of the handgun record 8f41c0 + w*0x530 + 0x240) gives
  the 12mm handgun, reserve min(requested, its +0x240) = its multiplayer
  max ammo, clip +0x80; 1a2f40 equips it. Nothing else is kept. (The
  earlier "8f4930 = record 1" reading was the decompiler dropping the
  R5900 three-operand mult.)
- Winner art when ranked first (1dc1a0, one player): winner_trim.tga at
  (264,123) in mode 0x10c41 (blend field 2: additive, the port's glow
  mode) and winner_win.vbm at (285,113); faded with the end-screen block.
  Frame choice (1f1d60, via 2061a0 -> 214ba0 -> 21a2d0): frame =
  floor(time_ms 2ac8b4 * fps * 0.001) % frames, with frames and fps from
  the PEG entry bytes 7 and 8 (1f0d40). winner_win.vbm has 15 frames and
  fps 0, so the PS2 always shows the first frame, as the port does.
  The in-match HUD stays drawn under the end screen as on the PS2 (169980
  is gated only by the player's +0x125 setup flag).
