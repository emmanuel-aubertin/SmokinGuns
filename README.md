# Smokin' Guns on the Dæmon engine

Smokin' Guns, the western first-person shooter, ported from ioquake3 to the
[Dæmon engine](https://github.com/DaemonEngine/Daemon). This repository holds
the game logic and the port's own data; the engine is built from a separate
Dæmon tree, and the 1.1 game data (`sg_pak0.pk3` and others) is not included.

## Layout

| Path | Contents |
|---|---|
| `code/game` | Server game logic (sgame): rules, weapons, economy, bots |
| `code/cgame` | Client game logic (cgame): HUD, effects, RmlUi menu layer |
| `code/botlib` | Quake 3 bot library, used by the sgame bots (`.aas` files) |
| `code/shared`, `code/ui` | Code shared by both modules; the 1.1 HUD scripting |
| `libs/` | RmlUi and Lua (git submodules) |
| `pkg/smokinguns/sgpx_src.dpkdir` | The port's own data: menus, fonts, shaders, configs |
| `misc/` | Icons, SG's `.hit` file tool (`win32/hitfilemaker`), a duel log script |

## Build (macOS)

```sh
git submodule update --init
cmake -S . -B build -DDAEMON_DIR=/path/to/daemon -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DBUILD_GAME_NATIVE_DLL=ON -DBUILD_GAME_NACL=OFF
cmake --build build -j
```

`DAEMON_DIR` is a Dæmon 0.56.2 tree with the Smokin' Guns engine patches.

## Game data and running

The 1.1 paks are loaded as legacy paks, under Dæmon package names:

```
~/Games/SmokinGuns/daemon-pkg/smokinguns/
    sg-pak0_1.1.dpk           -> sg_pak0.pk3
    included-fanpak0_1.1.dpk  -> included_fanpak0.pk3
    baseq3.pak0_1.1.dpk       -> baseq3/pak0.pk3
```

Then run `./run-macos.sh` (see the script for `SG_DATA` and `SG_HOME`).

## Licences

The code is GPL v2 or later (`COPYING.txt`). Menu files and assets taken from
Unvanquished keep their licences, listed in
`pkg/smokinguns/sgpx_src.dpkdir/ui/README.md`. `ChangeLog` is the history of
Smokin' Guns up to 1.2.
