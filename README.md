# Open Red Faction

[![Red Faction Original Xbox box art: full sleeve with back, spine and front](docs/artwork/xbox-full-sleeve.jpg)](docs/artwork/xbox-full-sleeve.jpg)

[Print-ready sleeve and disc, editable files, and XBMC4Gamers artwork](docs/artwork/)

A from-scratch C/C++ reconstruction of Red Faction (2001) for the **original
Xbox**, running on a stock 64 MB console. It is a rebuilt engine, not a patch
for the PC game: behaviour is worked out from the original PC and PS2 versions
and rewritten.

**Status: work in progress, in development testing.** The campaign has not been
played start to finish yet, and there is no public release.

| | |
|---|---|
| ![Main menu](docs/images/console-main-menu.jpg) | ![A guard attacking the player in the mines](docs/images/console-campaign-mines.jpg) |
| Main menu, built from the PS2 version's art | Campaign: a guard attacks in the opening mines |
| ![Flamethrower firing](docs/images/console-flamethrower.jpg) | ![Rocket launcher with a smoke trail](docs/images/console-rocket-launcher.jpg) |
| Flamethrower | Rocket launcher |

*All captured from a real Xbox, December 2026. The weapon shots are from a test room.*

## Progress

**In the game now**
- Campaign levels with scripted events, level changes, saving and loading
- Weapons, pickups, and enemies that spot you, chase you and fight back
- GeoMod: rockets and explosives carve real holes in walls, and the Driller tunnels through rock
- Vehicles: Driller, APC, Jeep, Fighter and submarine
- Bot matches on the multiplayer maps
- PS2-style menus, movies, music and sound
- 720p widescreen

**Speed on the console:** the campaign targets 30 frames per second at 720p. A
bot match with 4 bots averaged about 56.

**Still to do**
- Play the whole campaign through and fix what turns up
- A rare bot animation error, and bots that go quiet in some matches
- Some props float slightly above the ground
- An installer that builds the game from your own discs
- Two-player split screen: about 25 frames per second today, 30 is the goal

The full list is in [TO-DO.MD](TO-DO.MD).

## Building

**No game files are included.** You need your own copy of Red Faction for PC,
and the PS2 disc if you want the PS2 menus and movies. Builds contain original
game data, so keep them private.

With [NXDK](https://github.com/XboxDev/nxdk) and MSYS2 (Clang64) installed and
the PC game files in `Installed_Game/`:

```sh
bash tools/build-xbox.sh --tester
```

This produces `build/xbox/redfaction-tester.iso` and a ready-to-copy folder,
`build/xbox/tester-disc/`. A fresh checkout also needs a few data files prepared
from the original game, which is not yet a one-step process. See the
[launch guide](docs/XBOX-TESTER-LAUNCH.md) for requirements and controls.

## More

- [Architecture](docs/ARCHITECTURE.md)
- [Development notes](docs/DEVELOPMENT.md): PC build, emulator checks, analysis tools
- [Sources and evidence](docs/PROVENANCE.md)

This is an unofficial fan project, not affiliated with or endorsed by the
owners of Red Faction. Red Faction and its assets belong to their respective owners.
