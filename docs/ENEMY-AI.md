# First-pass enemy awareness and combat

Current sight (2026-12-18): target acquisition now follows the original
401de0/403a80 scan; see `src/diagnostic/scene_ai_sight_rules.inc` for the rule
list and addresses (593b70 hostility table, max(weapon AI range,100) range,
actor840 cone, 408ac0 ally cone bypass, alternating body/eye origin, disguise
conditions, mode 11 noise, 403bb0 spotted shout with a 10 m alert). The
20-unit / 120-degree / 30-frame figures below describe the earlier stand-in
and are superseded. Written from the decompiled export; not yet run.

Current integration (2026-10-03): autonomous opposed-NPC sight now connects
friendly allies and hostiles to the existing reactive combat path. A focused
stock64MiB Xbox encounter verifies independent acquisition, bilateral damage,
one death and survivor target release with no further fire. See
[NPC-OPPOSED-COMBAT.md](NPC-OPPOSED-COMBAT.md) for scope; [NPC-REACTIVE-SAVES.md](NPC-REACTIVE-SAVES.md) records
the passing ordinary Xbox save/fresh-load continuation. Ordinary hitscan/pellets now select the nearest actual actor or shield independently of the intended AI target; see [NPC-ACTOR-INTERCEPTION.md](NPC-ACTOR-INTERCEPTION.md) for validation scope. Older sections below record earlier implementation stages.

The shared scene now checks unalerted, visible, alive armed actors every30
simulation frames, staggered by actor index. Authored affiliation0 can acquire
the player within20 world units and a120-degree forward cone when the retained
static/moving geometry ray is clear. Acquisition waits30 frames before firing;
alerted actors then attack every60 frames within the supported weapon
range (pistol20, rifle30, Riot Stick2.6), with a fresh obstruction check.
Unsupported weapons retain the provisional40-unit attack limit. Damaging an armed actor also provokes retaliation regardless of affiliation.

These distances, cone and timing are practical port policy, not reconstructed
original AI. The affiliation values are corroborated by Dash Faction's
[ObjFriendliness declaration](https://github.com/rafalh/dashfaction/blob/master/game_patch/rf/object.h):
0 unfriendly,1 neutral,2 friendly,3 outcast. No community implementation code
was copied. Original loader field evidence is in entity-loader-fields-verification;
Set_Friendliness original action evidence is in door-event-actions-verification.
Runtime Set_Friendliness now updates this awareness owner as described below.

The existing two words per NPC retain alert/timing; global awareness counters
add32 bytes. There is no per-frame allocation for perception. No patrol, pursuit,
squad behavior, hearing, disguise, shooting animation or weapon-specific AI is
implemented here. Alerts persist until death/respawn; original alert decay is open.

`python tools/replay_enemy_awareness.py` checks240 frames without player fire:
staging near hostile8456 acquires two guards and receives8 hits (health61.6);
staging near neutral miner8431 acquires none and retains100 health. Nonhostile
and range rejections are observed. Facing/obstruction rejection branches are
not separately demonstrated by these routes. Neutral guard8326 has another
hostile nearby; its encounter must not be treated as an isolated neutrality test.

`tools/replay_enemy_combat.py` covers provocation, killing one of two attackers,
and fatal damage. `tools/replay_player_life.py` holds Use before death and checks
fresh-press recovery, restored vitals/ammo and real movement after respawn.

Stock64MiB XEMU240-frame PASS: awareness and combat state match PC, with
2 acquired guards,8 hits,health61.6 and matching final HUD samples.7115
available pages at completion (not peak memory):
artifacts/xemu/replay-20260914-010332/report.json. Both builds and26 CTests pass.

## Scripted allegiance

Set_Friendliness (type30, original action4bc280, off no-op4b9f80) now
dispatches resolved registered links through the scene service, including
delayed event ticks. The value comes from authored words[0]. NPC and player
damage affiliations are updated; the practical NPC combat alert and due time
are cleared so the new affiliation takes effect on subsequent awareness ticks.
Non-entity objects remain unsupported by the scene service. This does not
claim the original object+560 targeting side effects or all original AI state.

The npc_motion_residency test exercises the actual scene callback through
registered runtime events: absent backend, stale generation, duplicate links,
immediate friendly change clearing an active alert, and delayed hostile change.
Both PC/NXDK builds and26 CTests pass. Eight bytes of borrowed callback/context
are added to the32-bit trigger owner; no event-time allocation. End-to-end
authored mission sequences in XEMU remain to be verified.

## Authored attack range (2026-09-14)

The primary-weapon reader now accepts the optional `$AI attack range:` pair.
It retains the first value for this single-player implementation and validates
both finite positive values. Missing range stays zero so callers can retain
their explicit fallback. Duplicate, truncated and invalid pairs preserve output.
Installed pistol/rifle/Riot Stick pairs are respectively20/20,30/30 and2.6/2.6;
all supported pairs agree. The table comment describes this as the range the
AI attempts to stay within while attacking. No claim is made that the original
uses the same hard firing cutoff or pursuit hysteresis as this first pass.

Supported firearms pursue outside their range and stop at80 percent of range.
Riot Stick keeps its2.2-unit stopping threshold within the authored2.6 reach.
The same definition supplies damage kind. Unsupported classes retain the
existing20/16 pursuit thresholds and40-unit firing fallback.

The weapon-resource test verifies installed values, distinct paired values,
missing/default fields and malformed/duplicate preservation. PC full-spawn
3,000-frame rescue/cell-exit passes. PC and NXDK builds pass.

`tools/replay_cover_combat.py` extends the generated3,000-frame spawn replay
to3,600 frames: advance, aim, nine semiautomatic shots, retreat and reload.
Four shots hit and kill guard8490; the player returns to the doorway at
(24.540,-4.118,10.210), reloads to16 rounds and survives with damage taken.
A standing exploratory variant dies at frame3587. This is one fought encounter,
not a cleared corridor or completed section. Generate the prefix first with
`python tools/replay_area2_spawn.py`, then run the combat script.

Stock64MiB XEMU `render-20260914-205728` completes3,600 frames and all28
selected PC/native comparisons. COMBAT is `[9,4,1,42664586,...]`: nine shots,
four hits, one guard kill. Ammunition matches16 loaded,116 reserve and one
reload. Player health matches47.19998. Free memory is4,304 pages (16.8125MiB).
The harness closes its own process; no RF emulator remains. Reproduce with:

```
python tools/replay_area2_spawn.py
python tools/replay_cover_combat.py
python tools/xemu_render_check.py --spawn --level L2S2a.rfl --input artifacts/cover-combat-replay/input.bin --seconds 540
```

This proves the connected spawn/rescue/guard-kill/retreat/reload sequence. It
does not establish complete encounter balance or a cleared path to the exit.

## Two guards and medical recovery (2026-09-14)

The read-only `rf_scene_npc_combat_row` snapshot exposes stable IDs, weapon,
combat orders, body/eye positions and health while owners are alive. PC replay
tracing emits it at the beginning of the last simulation frame, before teardown;
it is not a post-final-frame snapshot and does not alter NPC state.

`python tools/replay_cover_combat.py --second-guard` passes4,000 PC frames:
guards8490 and5677 die from13 player shots/eight hits; two reloads leave16 loaded
and112 reserve. The player retreats alive. The snapshot verifies both deaths.

`--medical-crate` extends this same uninterrupted spawn route to4,500 frames.
The player walks back into the room, holds Use near trigger8549, opens the
little crate via key8552, and collects medical kit8553. The pickup restores25
health; the player ends at(25.543,-4.118,4.214) with48.2 health. No actors, events,
health or player placement are injected. Remaining guards and the exit are open.

The4,000-frame native attempt render-20260914-211422 was manually closed by the
user during loading and is not gameplay evidence. QMP disconnect cleanup now
releases its socket without throwing on a reset, so disc restoration can run.
New render checks persist original disc settings in disc-restore.json before
mutation. That interrupted older run had no persistent backup: its exact replay
was removed; the existing spawn/level selection and controller flag were retained.

A same-route PC control with crate Use omitted ends at the same position,
leaves the crate closed, takes no kit8553 and restores zero health (23.2 health
remaining). Reproduce with `--crate-closed-control`; merely walking into pickup
range through a closed lid does not collect the kit.

Stock64MiB XEMU `render-20260914-212459` now passes the full4,500-frame medical
route and all28 selected final PC/native state comparisons. Two kills/eight hits,
13 shots, two reloads, kit8553 collection and crate key8552 agree. Final health
is48.19999; free memory is4,304 pages (16.8125MiB). The pickup CPU-vertex count
is backend-specific and excluded as before; this is selected final-state parity,
not a comparison of every frame or every subsystem. Disc restoration was checked
against the persisted backup and no project XEMU remains after owned cleanup.

```
python tools/replay_cover_combat.py --medical-crate
python tools/replay_cover_combat.py --crate-closed-control
python tools/xemu_render_check.py --spawn --level L2S2a.rfl --input artifacts/cover-combat-medical-replay/input.bin --seconds 600
```

## Four kills and onward corridor (2026-09-14)

`tools/replay_area2_corridor.py` preserves the medical replay through frame4199,
then turns to face the two pursuing Riot Stick guards immediately. A delayed
turn at4500 instead kills only one guard and the player dies at4814; this is
route timing evidence, not a reason to weaken damage or grant health.

The earlier turn kills5676 and5678 as well as the two prior guards. PC completes
5,350 frames alive with48.19999 health,29 shots,18 hits,four kills and three
reloads (16 loaded,96 reserve). It then walks out of the rescue room, through
the hall and the northern doorway to(27.092,-4.145,28.662). No placement, event,
health or damage injection is used. NPC snapshots verify all four dead IDs.
Native verification of this extension is pending; the4,500-frame native medical
route remains the latest passing Xbox evidence. This does not clear every guard.

Further PC exploration reaches the western room and rear oval room. Guard5029
still threatens that route; medical kit8047 can be collected, but lingering in
the rear room kills the player. The attempted direct north approach stops near
(4.376,-5.118,49.437). Static geometry slices at y=-5.1 and y=-3.8 show a solid
northern wall on this floor and an offset upper exit passage connecting from
the east near x7.5,z51.5. The rear room is not a direct entrance to that passage.
The eastern upper approach, its elevation changes and uninterrupted section exit
remain unverified; do not substitute a teleport or forced exit for this traversal.

Reproduce the verified continuation after generating its medical prefix:
```
python tools/replay_cover_combat.py --medical-crate
python tools/replay_area2_corridor.py
```

## Native corridor and eastern firefight (2026-09-14)

Stock64MiB run `render-20260914-214750` passes5,350 frames and all28 selected
final PC/native comparisons for the four-kill corridor route. Free memory is
4,255 pages (16.621MiB). Original disc settings match the saved restoration
manifest afterward and no project XEMU remains.

`tools/replay_area2_east.py` extends the authored-spawn route to6,250 PC frames.
It takes the far eastern ramp at x50, approaches door triggers7816/8058 centered
near(46.981,-4.771,38.495), and fights from(47.108,-5.118,38.624). Four pistol
shots each kill8071 and5683. The full route records37 shots,26 hits,six player
kills and four reloads;16 rounds remain loaded with88 reserve and15 health.
The six dead IDs are checked in the live NPC snapshot. The initial higher aim
missed both guards; correcting pitch produces eight hits from eight new shots.
This extension is PC evidence only; native remains the5,350-frame corridor run.

Exploratory ordinary-input continuations cross the chamber alive, approach
trigger7827 at(18.481,-4.771,46.495), and enter the room before the exit ramp.
The lower floor contains a long central fixture (approximately x12.8..15.1,
z47.6..59.1) absent from the earlier higher slice. The exit ramp near x7.75..9.625,
z50.5..52.5 rises from y-5.0625 to-3.875 (static faces7040/7041). Standing
movement/jump attempts remain obstructed. Crouch clearance, breakable geometry,
and precise collision behavior there have not yet been distinguished. No full
section-exit claim or forced exit is made. Full six-kill native verification and
resolving this last approach are open.

## Uninterrupted Area2 exit (2026-09-14)

The obstruction is resolved by the route: a centered approach at x11.5,z51.6,
a jump at frame6810 and crouch from6822 allow entry over the raised static ramp
and into the low passage. Crouched movement reaches the authored exit normally.
No collision bypass, removed geometry, injected event, forced placement or
health grant is used. Previous standing/poorly centered attempts did not prove
an engine collision defect; crouch plus alignment succeeds with existing code.

`tools/replay_area2_exit.py` continues the verified6,250-frame six-kill prefix.
The PC run passes7,450 frames and transitions L2S2a.rfl to L2S3.rfl via5150 at
frame7275. Player health15, loaded16/reserve88 pistol rounds and the consumed
kit8553 persist. Combat counters reset for the new section, so the six-kill
assertions belong to the separately checked prefix, not the destination snapshot.
The test checks one natural exit and retained player state; it does not establish
retail parity, every optional encounter, revisit state or the entire campaign.

The native render harness bound is raised to9,000 frames/900 seconds to cover
this uninterrupted section and loading its successor. Xbox still reads one
replay record at a time; the change does not allocate the whole replay in guest
RAM or change the stock64MiB target. Native verification is pending.

```
python tools/replay_area2_east.py
python tools/replay_area2_exit.py
python tools/xemu_render_check.py --spawn --level L2S2a.rfl --input artifacts/area2-exit-replay/input.bin --seconds 900
```

Native confirmation: stock64MiB `render-20260914-220704` passes all7,450 frames
and28 selected final-state comparisons. Xbox takes the same5150 exit at global
frame7275 into L2S3.rfl. Health15 and pistol88 reserve/16 loaded match PC after
175 destination frames. Destination free memory is4,679 pages (18.277MiB).
The input SHA256 equals the reproducible PC exit fixture. Disc restoration is
verified byte-for-byte against its manifest and the owned XEMU is closed.

This validates uninterrupted traversal and retained player state across the
natural section exit. Destination combat counters reset, so this final snapshot
does not independently count the six native kills before transition; the six
kills are directly asserted by the PC prefix and the four-kill native prefix
was separately checked. Full single-player completion remains open. Next focus:
L2S3 encounters and onward progression. Rough project estimate advances to~46%.

## L2S3 entry and natural return (2026-09-14)

`tools/replay_area2_return.py` extends the7,450-frame exit prefix and follows
the real return passage east. PC completes8,000 frames with transitions5150
at7275 into L2S3 and5151 at7688 back into L2S2a. The final live snapshot omits
retired8490,5677,5676,5678,8071,5683 and5458; ACTOR_RETIREMENT reports seven
retirements. Kit8553 stays consumed, health remains15, and pistol ammunition
remains88 reserve/16 loaded. This checks those concrete persistent states, not
all mission timers, movers, injured living actors or full revisit fidelity.
Native verification of this return fixture remains open.

The onward path instead runs west to x58.1, then north out of the low passage
toward z78.6. It activates the point-of-no-return door area near trigger8206.
Pistol guard2020 waits around(57.339,-1.107,78.765). An unarmed approach dies
after two enemy hits; the aimed attempt lands three shots, leaves him at30
health, and the15-health player still dies. These are PC observations, not a
proof that the encounter is impossible or that damage should be reduced.

The installed weapons.tbl gives the12mm handgun `$AI Spread Degrees: 3.0 4.0`
and the Assault Rifle2.0/2.0. The current enemy loop aims at its chosen target
and applies damage after range/facing/visibility checks without a spread ray.
This is an existing first-pass accuracy gap. The meaning of the paired spread
values and their original sampling still needs confirmation; do not assume they
are SP/MP values merely because some other table settings use that convention.
AI damage scaling and cadence remain open as already documented. Next work
should address these combat systems rather than indefinitely tuning a route
against provisional perfect aim. Rough estimate remains~46%.

## Authored firearm spread first pass (2026-09-14)

Local Dash Faction reference commit b2d61d9f66623b188907aae749c4c47c9e40ca25,
`game_patch/rf/weapon.h` WeaponInfo, labels the paired AI spread fields as
single/multiplayer plus a selected runtime value. This resolves the earlier
pair ambiguity: primary handgun SP spread is3 degrees, rifle2. The port now
parses the SP value and validates both finite values in0..90, rejects duplicates,
and preserves outputs on malformed input. Missing spread defaults to zero.
No third-party implementation was copied.

`rf_weapon_spread_ray` normalizes the aim axis, uses the existing deterministic
cone sampler, and preserves ray length. The cone is uniform in solid angle and
the table value is treated as its half-angle as an explicit first-pass policy;
original weapon sampling, difficulty scaling and RNG ordering are not claimed.
A dedicated RNG starts at1 for each section and does not consume audio RNG.
Zero spread consumes no RNG and returns the original ray exactly.

After a firearm attempt passes range/facing/visibility and emits presentation,
the sampled ray must intersect the intended target bounds and pass the existing
bullet-occlusion query before damage is delivered. Misses still count as shots,
including watched script Attack attempts. Melee is unchanged. Unsupported
weapons retain zero-spread fallback and are counted. Intercepting other actors,
impact effects, complete original accuracy, cadence and damage scales remain
open; damage is still the provisional10. This is not a tuned survival guarantee.

ENEMY_SPREAD reports firearm attempts,samples,target hits,misses,world blocks,
RNG state,unsupported fallback count,status. The exposed guard-recovery PC
fixture passes with27 sampled firearm attempts,24 target hits and3 misses;
no fallback or errors. The unopposed player still dies. Full-spawn3,000-frame
rescue also passes (eight firearm hits/eight samples). Older long-route health
and exact timing evidence predates this change and must be revalidated before
being claimed for the new build.

Tests cover2048 deterministic samples over horizontal, vertical and oblique
axes, cone bounds, ray length, zero-spread RNG preservation, malformed parser
output preservation and installed handgun/rifle values. PC and NXDK builds pass;
player_weapon_resources passes. Native exposed-encounter verification is pending.

Final-branch PC regressions: the exposed2,400-frame encounter passes, the
six-kill6,250-frame fixture passes, the natural7,450-frame exit passes, and the
8,000-frame return passes. The long route now carries48.1999855 health rather
than15, with ammunition unchanged. Exit/return checks compare health against
the checked incoming fixture instead of retaining the obsolete15-health value;
they still require positive damaged health, exact exits, ammunition and retired
actors. Cone tests pass. A miss-path bookkeeping branch caught in review was
corrected before the final native rerun; misses reach the final scripted-shot
accounting instead of returning through the pursuit/cooldown check.

Final native confirmation: `render-20260914-223924` passes2,400 frames and all29
selected PC/native comparisons on stock64MiB. ENEMY_SPREAD is
`[27,27,24,3,0,2146787367,0,0]` on both targets. Free memory is4,377 pages
(17.098MiB). This final run includes the reviewed miss-accounting correction.
The disc restoration manifest matches afterward and no RF XEMU remains.
The complete updated7,450/8,000-frame route is PC-verified; its new native
revalidation remains open rather than being inferred from the short encounter.
Rough project estimate remains~46%; next gameplay focus is L2S3 combat with the
new carried health and accuracy behavior.

## L2S3 first encounters after spread (2026-09-14)

`tools/replay_area3_entry.py` extends the complete Area2 exit replay to8,000 PC
frames. From the carried entrance position, west then north clears the low
passage, followed by ordinary aim/fire/reload input. Guard2020 dies from four
hits among seven shots; player health is38.599987, pistol16 loaded/81 reserve.
The outgoing Area2 transition remains5150 at7275. Native full-route validation
is pending; this continuation uses the accuracy implementation above.

`tools/replay_area3_maintenance.py` extends that sequence to9,000 PC frames.
It walks through maintenance trigger1103/door1100, then approaches1099 and kills
guard2047. Two L2S3 kills,14 shots/eight hits/two reloads are checked, with25
health remaining. The first crossing attempt stopped short; extending the
centered movement crosses the door using existing behavior. No forced trigger,
placement, invulnerability or health changes are injected.

Bounded inspection of original L2S3 entity records (level.c read layout) confirms
2020/2047 are guard1 affiliation0,2061 is miner1 affiliation2, and1762 is tech1
affiliation1. The nearby armed miners are not interchangeable hostile targets.
The maintained fixture checks2061 remains at100 health. Trigger1099 also links
the authored delayed Slay_Object2082/2083 events, which kill miners2058/2043
at2/2.5 seconds; their deaths are checked separately from the player's two kills.
Further guards, invulnerability event2084, scripted encounter completion and
the eventual L2S3 exit remain open. Rough estimate remains~46%.

Native entry confirmation: stock64MiB `render-20260914-224708` completes8,000
frames and all29 selected PC/native comparisons. The transition remains5150
at7275. The first L2S3 guard kill matches `[7,4,1,9371790,...]`, with38.599987
health and16 loaded/81 reserve. Free memory is4,678 pages (18.273MiB). This
revalidates the full updated Area2-to-L2S3 entry route with firearm spread;
pre-transition kill counters are still not inferred from destination counters.
Disc restoration is checked and the owned XEMU is closed. The9,000-frame second
guard/maintenance continuation remains PC-only evidence. Its final input and
live snapshot also pass the separate checks for dead2043/2058 and healthy2061.

Reproduce after generating the Area2 exit prefix:
```
python tools/replay_area3_entry.py
python tools/replay_area3_maintenance.py
python tools/xemu_render_check.py --spawn --level L2S2a.rfl --input artifacts/area3-entry-replay/input.bin --seconds 900
```


## L2S3 third guard: uninterrupted hall encounter (2026-09-14)

`tools/replay_area3_hall.py` extends the maintenance fixture to 9,600 frames.
It walks east while turning south, then fires on guard 1751 from the hall.
There is no placement, forced event, health grant or state reset: the full
Area2 rescue/combat/medical/exit prefix remains intact. PC completes with
three L2S3 kills, 19 shots/13 hits, 5 health and 16 loaded/70 reserve. The final
position is (98.539818,-0.848180,84.116463). Actor snapshots separately require
2020/2047/1751 dead, authored Slay victims2043/2058 dead, and friendly 2061 at 100.
A movement-only exploratory control died in the same hall; this is evidence
that the current low-health encounter can be survived with aimed fire, not
that combat balance or the full campaign is complete.

The installed weapons.tbl identifies weapon 8 as Assault Rifle, already one
of the three supported primary definitions. The earlier working assumption
that guard 2114 required another weapon implementation was incorrect. Further
combat, the elevator shaft climb, scripted arrivals and the L2S3 exit remain
open. The native harness now accepts up to 12,000 streamed input frames (the
Xbox player already supports 60,000); its 900-second wall-time cap is unchanged.

Reproduce after the maintenance prefix:
```
python tools/replay_area3_hall.py
python tools/xemu_render_check.py --spawn --level L2S2a.rfl --input artifacts/area3-hall-replay/input.bin --seconds 900
```

Next-route asset evidence: L2S3 item 2115 is a Shotgun at (100.591,-1.704,74.312);
medical kit 1931 is at (108.702,7.131,60.701). These are authored item-section
positions, not verified reachable pickups in this replay. Shotgun gameplay
is outside the current three-slot player implementation and is now a TO-DO.

Shotgun table baseline for the next implementation: four projectiles, eight
shells, two-second reload, 1.50-second primary and 0.225-second alternate wait;
SP primary/alternate spread is 3/6 degrees, with damage 40. These values
are parsed directly from installed weapons.tbl; spread sampling and complete
primary/alternate behavior still require implementation and verification.

Xbox confirmation: `render-20260914-230916` passes all 9,600 frames and all
29 selected PC/native comparisons on stock 64 MiB. COMBAT is
`[19,13,3,9109642,3240099836,16,0,0]`, health is 5, and ammo is 16/70.
The natural transition remains UID5150 at frame7275. Free memory is
4,548 pages (17.765625 MiB). Per-NPC health assertions remain PC-side; the
native comparisons verify aggregate combat and shared player state. All 18
disc override files match the saved restoration manifest, and the owned
XEMU process is closed. Rough project estimate remains approximately46%.


## Shotgun resource and rules support (2026-09-14)

The shared primary definition now retains Num Projectiles (default one,
maximum32), SP primary spread and SP alternate spread (defaults to primary).
The parser keeps multiplayer clauses separate, rejects duplicate/out-of-range
values, and preserves the caller output on errors. Installed Shotgun settings
are verified as four projectiles,3/6-degree spread,8 shells,2-second reload,
1.50/.225-second firing waits and40 damage. These are data bindings; the scene
still needs shotgun selection, pickup support and multi-pellet damage.

The first-person view loader also retains a noncontinuous alt_fire action.
The fourth clip now loops only when alt_continuous_fire selects loop_fire;
ordinary alternate fire completes and returns to idle. This allows the
shotgun fast-fire clip without treating it as the baton's held taser loop.
Tests load fp_shotgun.v3c and all four authored clips, step each for180 ticks,
and verify return to idle. The existing baton loop checks still pass.
Shotgun resource residency is983,504 bytes and peak is995,100 bytes, inside
the existing1MiB weapon budget. This is resource/playback evidence, not yet
an in-game shotgun or its final camera placement. No Xbox runtime claim is
made for the new shotgun resource; NXDK compilation is checked separately.

Validation: PC Release build and player_weapon_resources pass; NXDK emits
default.xbe and the XISO successfully. The compatibility pistol initializer
explicitly sets the new alt_loop field to zero for the NXDK warning policy.
No emulator session was launched for this resource-only change.


## Playable shotgun first pass (2026-09-14)

Historical evidence only: the player primary behavior and corresponding replay
expectations below are superseded by [Player Shotgun shell dispatch](PLAYER-SHOTGUN-DISPATCH.md).
Accepted primary now spends two shells for eight rays, with one-shell fallback
to effective alternate; this source change is not yet compiled/runtime-verified.
The old one-shell/four-ray primary results do not validate the corrected path.

The shared campaign now exposes Shotgun as slot3 after pistol/rifle/baton.
Shotgun and10gauge_ammo pickups use the existing inventory grant path; cycle,
selected-weapon import and respawn supply recognize its weapon ID5. The scene
loads its four animations within the same per-weapon1MiB limit. The first-
person camera uses a fitted offset(-.020,.056,-1.071); visual polish remains.

Each shotgun firing action consumes one shell and casts four independent
rays using the existing deterministic uniform cone sampler. Primary uses3
and alternate6 degrees, with40 authored damage per pellet, nearest living
actor selection and bullet obstruction checks. These are practical sampling
and target-bound policies, not original spread RNG or precise hit meshes.
Shell, pellet, hit, kill, alternate-shot and RNG counters are exposed as
SHOTGUN for PC/native comparison. Other player weapons retain their existing
shot behavior. Alternate shotgun fire uses its one-shot fast animation;
baton held-fire behavior stays separate.

`tools/replay_shotgun.py` places the player once near actual L2S3 item2115,
then walks into pickup range and uses ordinary cycle/fire/alternate/reload
inputs. PC passes360 frames:8 shells picked up,5 shells fired,20 pellets,
5 damaging hits,1 guard2114 kill,4 alternate shots,3 shells left and0 reserve.
Friendly2061 remains undamaged; the player survives. Reload with no reserve
creates no ammo. A native framebuffer from the PC replay confirms a visible
shotgun. This staged fixture does not prove uninterrupted campaign access,
reload transfer from reserve, or level-transition persistence. Those remain
open. Rifle selection, switching back to pistol and skipping unowned weapons
also pass the existing PC regression cases.

Native confirmation: `render-20260914-233349` passes360 frames and all30
selected PC/Xbox comparisons. SHOTGUN matches
`[5,20,5,1,4,2795942921,0,0]` exactly. The native framebuffer shows the
first-person shotgun, and the stock64MiB guest retains4,413 free pages
(17.23828125MiB). All18 saved disc files are restored and the owned XEMU
is closed. Rough project estimate is now approximately47%; the full
campaign, remaining weapons and visual parity are still incomplete.

Additional PC regressions: all five replay_riot_alternate cases pass (held,
release, exhausted battery/bash, replacement battery, both buttons), alongside
the three weapon-selection cases. No new GitHub screenshot was uploaded.


## Shotgun reload and transition checks (2026-09-14)

Historical results below predate the corrected player Shotgun dispatch.
Primary-shot ammo, transfer and transition expectations must be reconciled
with [the two-shell dispatch](PLAYER-SHOTGUN-DISPATCH.md) before reuse; unchanged
alternate-only results remain evidence for the old revision only.

`tools/replay_shotgun_state.py` adds four PC cases. For reloads, it stages
near authored L7S4 shotgun11087 and walks into normal pickup contact with
nearby ammunition. The player then selects the shotgun and fires/reloads:

- Manual,219 frames:7 loaded/32 reserve, no transfer yet,2 reload ticks left.
- Manual,221 frames:8 loaded/31 reserve, exactly1 shell transferred and1 reload.
- Automatic,360 frames:8 alternate shots/32 pellets empty the magazine;
  automatic reload restores8 loaded from reserve, leaving24. No inventory grant.
- Return,240 frames: stage at L2S3 item2115, acquire/select/fire once, dispatch
  authored exits5151 and5150 at global61/181, then revisit the retired item.
  Selected weapon5 and7 shells survive both transitions; the shotgun pickup
  remains retired and grants no duplicate ammo. The destinations are L2S2a
  and L2S3. This proves the dispatch/import path, not traversal of those exits.

The first attempted ammo fixture at L10S1 did not reach the pickups: its
staged approach fell to a lower floor. It is not evidence of a reload bug.
L7S4 uses actual successful contacts with the authored gun and ammo; that
fixture establishes reload behavior without adding a test inventory grant.


Xbox results: reload run `render-20260914-234051` passes360 frames and all30
comparisons, with ammo[5,24,8,8,1,0,448,0] and4,835 pages free(18.887MiB).
Round-trip run `render-20260914-234251` passes240 frames and all30 comparisons;
ammo remains[5,0,7,0,0,0,448,0], and both transitions match PC (61 and181).
The returned L2S3 guest has4,443 pages free(17.355MiB). Both are stock64MiB.
The pickup remains consumed on revisit, with no second grant. All18 saved
disc files match restoration manifests and no project XEMU remains running.
Manual timing boundaries are PC evidence; automatic reload and round-trip
state have native confirmation. Rough estimate remains approximately47%.

Reproduce:
```
python tools/replay_shotgun_state.py
python tools/xemu_render_check.py --level L7S4.rfl --archive levels2.vpp --item-uid 11087 --input artifacts/shotgun-state/automatic.bin --seconds 240
python tools/xemu_render_check.py --level L2S3.rfl --item-uid 2115 --input artifacts/shotgun-state/return.bin --exit-uid 5151 --return-exit-uid 5150 --seconds 300
```


## First L2S3 ladder: body contact (2026-09-15)

The uninterrupted route now acquires item2115 after four L2S3 guard fights.
The first selection attempt preceded pickup and fired the pistol; moving
cycle to9752 and using shotgun alternate fire at9760..9789 survives with
five health and five shells. Guard2114 dies, bringing L2S3 COMBAT to22 shots,
18 hits and4 kills; SHOTGUN is[3,12,5,1,3,10044473,0,0].

The next ladder exposed a real contact gap. Region102 is centered at
(101.625,1.75,66.75), with full dimensions(1,5,1). Collision stops the player
center aroundx100.636, outside the box's left edgex101.125. A center-point
region query never entered it, even with a jump; the player stayed below.
The shared first-pass adapter now retains point-region priority, then checks
actual player spheres against kind1 climbing boxes using closest-point
sphere/OBB distance. Kind2 regions keep point-only behavior. There is no
collision bypass or allocation. The existing reconstructed point-query
function remains unchanged. This contact policy is a practical port fix,
not a claim about original ladder acquisition semantics.

Tests cover wall contact, separation, corner misses, rotated boxes, local
sphere centers, kind2 behavior and invalid-input output preservation. PC
Release, ladder_contact and NXDK builds pass. On the identical full replay,
the new query reaches(100.635559,4.780417,66.865967) at10,800 frames; the old
point query ended at the same approach aroundy-.868 without any climb entry.
The10,950-frame extension steps off and lands at(98.489456,3.381521,65.357544)
in walking mode. Four guard kills, five health, five shotgun shells and the
healthy friendly miner2061 survive. The main shaft climb and exit remain open.

The jump-assisted reference still has top-edge enter/exit cycling while
holding climb input (28 entries/27 exits before stepping off). This needs
smoothing. A shorter item-staged fixture starts lower and did not reproduce
the successful climb; it is not used as proof. Full-route input and log checks
are factored in replay_area3_shaft.py, with --landing for the extension. Both
builders match the executed inputs byte-for-byte and validate their real logs.


Native confirmation: `render-20260915-000258` completes10,800 frames and all30
selected PC/Xbox comparisons. PC_PLAY_BODY matches every word, confirming
native position/height matches the full-route PC climb; the detailed climb
transition counters are PC evidence, not an added native comparison here.
COMBAT[22,18,4,9896086,3251109886,5,0,0], SHOTGUN[3,12,5,1,3,10044473,0,0]
and selected shotgun/five shells match. Health stays5. Stock64MiB free memory
is4,253 pages(16.61328125MiB). All18 disc overrides restore correctly and the
owned emulator is closed. The10,950-frame upper-landing extension remains
PC-only; main-shaft traversal and smoother ladder transitions remain open.
Rough project estimate stays approximately47%.

Reproduce after generating the hall prefix:
```
python tools/replay_area3_shaft.py
python tools/replay_area3_shaft.py --landing
python tools/xemu_render_check.py --spawn --level L2S2a.rfl --input artifacts/area3-shaft-replay/input.bin --seconds 900
```

## Aim spread and time between shots (December 23, 2026)

- Spread: RF.exe `4c8770` multiplies a non-player shooter's `ai_spread_degrees` by the table at `593e04` (1.8, 1.5, 1.2, 1.0 from Easy to Impossible). PS2 table `28e990` holds the same values; neither exempts multiplayer. Port: `combat_enemy_spread_degrees`.
- Delay: RF.exe `425830`. Continuous-fire weapons wait twice their fire time. Others wait their fire time (rail and fusion 6000 ms, rocket 4000 ms, HEAP 1500 to 3499 ms, scoped rifle 400 to 599 ms or 60 to 159 ms) plus 0 to 200 ms unless melee. Port: `campaign_npc_cadence`.
- Measured with the pistol on the PC build, standing player, L1S2: Easy 22 hits of 127 at 12 to 20 m, Impossible (the old aim) 30 of 97; past 20 m, 3 of 39 against 11 of 32.
- The single-player firing gate is still a 30 degree horizontal cone; the original uses a dot product of 0.9 in three dimensions.

## Fear, held fire and security cameras (December 23, 2026)

- Fear: RF.exe `406fb0`, `407570`, `403320`, `41a350`, `404120`, `404f70`, `4085f0`. Port and rule list: header of `scene_npc_fear.inc`. `407fb0`: an armed humanoid hit by its own target runs 2 to 3 s one time in four. `405af0`: a melee-only fighter runs 5 s from a manned vehicle it can see. The 1 to 3 s flee from fire particles (`495120`) is covered only by our burning panic.
- Held fire: `402180` with `40c5b0`. No new shot starts while a living, visible character of the shooter's own side (outcasts excepted) has a body sphere on the muzzle to target line. Port: `scene_sight_friend_blocks`; retry after 18 frames.
- Security cameras (class `camera2`; `464010` gives mode 2 the camera mode 15): `404360` sweeps between two authored yaw limits and rests 4 s at each; `404700` looks every 600, 450, 300 or 200 ms by difficulty within 30 m; `4048b0` sends the characters whose record names the camera and fires its Alarm event; an unseen target beyond 20 m is dropped. Mode 11 (`404290`, `4042c0`, `404530`) only watches. Port: `scene_security_camera.inc`.
- Cameras use the static turret owner (`scene_turret_cameras_open`), appended after the authored and generated turrets so the saved turret rows do not change. Camera state is not saved.
- Checked on the PC build: L2S1 (4 cameras) and L3S1 (3; 2162 spots the player and sends 2 guards), and an older L2S1 save loads. Alarm firing and destruction are not exercised yet.

## Script-led audit, chapters 3 to 5 (December 24, 2026)

- Placed dead: `464010` with a named corpse pose calls `416940`; the body never fades, is outside the five-body limit and counts as living for When_Dead. Port: `scene_authored_corpses.inc`. It runs after the save is read (frame 0) and after the saved bodies are matched, or older saves are refused.
- Per-character switches of `464010`: `rf_level_entity_switches_read`, applied in `scene_npc_switches.inc`.
- Holstered: `408f00` sets 7d0 bits 0x300; taking a target runs `408f20`; `407500` clears 0x100 (may fire) and 0x200 (weapon shown). Port: `scene_npc_unholster.inc`.
- Attack order during a Goto waits for arrival: `scene_latched_attack.inc`.
- Triggers (`scene_trigger_extra.inc`): `4bf8a8` keeps an attached trigger on its character and disables it while that character is hidden; `4c06d0` rejects a prop trigger once the prop is gone; `48be00` lets a trigger with flag 2 react only to a projectile fired by the player.
- Attached and shot triggers were ignored before: L1S1, L7S2 and L19S3 use the first kind; L1S3, L4S4, L6S2, L6S3 and L7S1 the second. Prop triggers: L3S1, L3S2, L5S4.

## Script-led audit, chapters 6 to 8 (December 24, 2026)

- Cutscenes: level table 45b950 picks the RFCS mix; one-shot sounds, music and alarm stop, and L6S3/L8S4/L11S3/L14S3 freeze AI (`scene_cutscene_rules.inc`).
- UnHide 4bcdf0: a non-friendly character waits, retried every 500 ms, while the player has a clear line to it.
- Alarm: linked characters appear and run to the player instead of attacking from anywhere.
- Teleport_Player 4b9820/45bb00 calls 4279d0 first: out of the seat with no search for a free spot.
- Boarding 4a1970 -> 427240 has no fit test, so a landed Fighter now uses the head-path rule already used for the Jeep and APC.
- Never-leave: 464010 late switch 12 sets +814 bit 0x80. A Fighter authored with it (L7S2 3472) is the player's vehicle.
- Load_Level 4bb970 marks the player's host 426fc0 to travel. We add one record to the next level's entity section and seat the player on arrival (`scene_vehicle_carry_level.inc`, `scene_vehicle_carry.inc`; save wrapper RFCV1). Same-class rule is ours, for the 64 MB budget.

## Script-led audit, chapters 9 to 11 (December 24, 2026)

- Black_Out_Player fades (1.5 s out, 6 s in by default) and holds; its kill and fail flags act at full black (`scene_blackout_tick`).
- Ambient creatures: `403880` sends a waiting ambient flyer or swimmer to a random nearby node. Orders and patrols of flying and swimming modes are three-dimensional. Port: `scene_creature_routes.inc`; patrol admission in `scene_authored_patrol.inc`.
- Asleep: `464010` stores the authored mode as the default (`407eb0`) and enters it (`407ee0`). Mode Catatonic does not think; an order replaces it and the default returns when the order ends. Port: `scene_npc_sleep.inc`.
- Hidden: `41e4b0` returns at once for a hidden character (`40a110`), so orders and patrols start when it is shown.
- Held against a wall and a sloped floor together, a walker moves along the line where they meet (`scene_npc_crease_step`). This is our own rule, standing in for the original's sphere physics.
- Saves: a starting tilt is ignored when loading into a fresh scene; grenades have no magazine; a character on a platform is saved by position and finds the platform again on the first step; a swimming player is recognised at load by a position below the water surface.

## Script-led audit, chapters 12 to 14 (December 25, 2026)

- Sleep: only the loader sets the default mode (`407eb0`). Set_AI_Mode is a temporary hold that the next order clears (`scene_npc_sleep.inc`).
- Hand-held props: the last two strings of an entity record name a left and a right model, drawn from the hand tag and removed by Drop_Weapon (`4b9c20`). Port: `scene_held_props.inc`.
- Vehicle routes: `40bb70` counts a node as reached at 3 units for a Jeep or APC, or inside the node's radius less the hull's (`40b2e0`). `40b6d0` scales the throttle by how squarely the hull faces its target and never slows for a node. Port: `scene_vehicle_ground_node_reached`.
- Running over: `427550` calls `41a000` for each body a vehicle touches. A class with the crusher flag, squared speed over 0.5 and a flesh contact call `429790` (1,000,000 damage of type 9, squash sound); the contact is then dropped. Port: `scene_vehicle_crush.inc`. The player on foot is left out.
- Steering: a wheel resting on the floor blocked every turn in `scene_vehicle_collision_resolve`. Floor contacts are now tried again slightly above the floor. This is our own rule, as our contact solver differs from the original's.

## Script-led audit, chapters 15, 17 and 18 (December 25, 2026)

- Triggers: `48bb00` offers every object that touches a trigger to `4bfc60`/`4c06d0`, so an AI-driven vehicle passes filters 1, 2 and 3. Port: `scene_vehicle_other_triggers` in `scene.c`.
- Attack on a prop: `4bcac0` stores any linked object as the target. Port: `scene_prop_attack.inc` aims a Shoot_At order at the prop. Seeing the player ends the order; that rule is ours.
- Losing sight: `405af0` and `406cc0` drop the target of every class once class field 718 has passed. Port: `scene_blind_pursuit.inc` for soldiers on foot, `scene_robot_blind.inc` for the rest.
- Retaliation: `407fb0` ignores damage from oneself and from one's own side, so a blast of its own does not end an order.
- UnHide: `4bcdf0` waits until the player cannot see the spot, except for friendly and named characters. Already in `scene_cutscene_rules.inc`.
- Creation bit 4 (`nocollide`, L18S1 companion 8614) becomes object flag 0x20000. Already honoured by `collision.c`.
- Remove_Object on an emitter: `45d630` -> `4973d0` switches it off.

## Script-led audit, chapters 19 and 20 (December 25, 2026)

- Spotting: `403a80` passes `401de0` the larger of 100 and the attack range (`4077a0`, `401cc0`: the level's own range, else the weapon's). Port: `scene_vehicle_ai_acquire`, `scene_vehicle_ai_reach`.
- Vehicle attack movement (`406cc0`): `406b70` asks for a chase when the target is beyond attack range (1.5 times it from idle) or unseen for 500 ms, never for attack style 2. A chase follows the target's live position, seen or not. Back in range it idles 500-1000 ms, then `4065d0` flies a random route for 3-8 s. This replaces the earlier "last seen point" rule. Port: `scene_vehicle_ai_move_tick`.
- Facing: `406990` turns the craft to its target (`40cb50`) while `40b6d0` moves it along the route (7d0 bit 8). Port: `scene_vehicle_ai_steer`. A craft that gains no ground for 2.5 s picks a new route; that rule is ours.
- Firing: `401930` stops beyond weapon field +cc. No code writing that field was found, so ours keeps to attack range.
- Boarding: `4a1970` -> `42a130` refuses a craft with 810 bit 0x10000, set by the level for piloted craft. Port: `scene_vehicle_manned`; a Jeep still answers by seat.
- L20S2 special cases in the original: `4b9820` teleports the craft with its player; `45bb00` deletes Fighters without a pilot when a cutscene starts; `4316a0` switches off trigger 18344 when it ends.
- Snakes (class 728 bit 0x20): `41ee40` crushes the player along the fallen body, 1600 ms after death (2000 ms over radius 6). Port: `scene_snake_fall.inc`, for one second after landing.
- Cutscene start: `45bb00` removes every object on the weapon list (`8723b4`) and `505c70`/`5059f0` stop every sound, loops too. A looping ambient sound stays quiet until the listener has left its range and returned (`505ec0`). Port: `scene_cutscene_shots.inc`, `scene_cutscene_mix_start`.
- Room hearing reads the last drawn view's room flags. That view is freed with the level, so closing a level now clears the pointer (`scene_hearing_view_set(NULL)`).
