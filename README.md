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

## Get the code

```sh
git clone --recursive -b daemon/port https://github.com/emmanuel-aubertin/SmokinGuns.git
```

`--recursive` also fetches the engine: the `daemon` submodule is Dæmon 0.56.2
with the Smokin' Guns patches (branch `engine/daemon-0.56.2` of the same
repository). In an existing clone, run
`git submodule update --init --recursive`.

The engine patches, on top of Dæmon 0.56.2:

| Patch | Why |
|---|---|
| Nettle 4 build fix (from upstream) | Builds with current Nettle |
| Game name `smokinguns`, no Unvanquished master servers | The server list showed Unvanquished servers |
| VMs can list maps inside legacy `.pk3` files | SG 1.1 maps in the map lists |
| A resolution of another shape is stretched to fill the window | 4:3 showed black bars |
| A saved resolution bigger than the display falls back to the display's | Half the picture showed on a smaller screen |
| `depthFade` sprites read the frame's depth instead of copying the MSAA screen | Molotov fire dropped to ~45 fps with MSAA |
| Fullscreen waits for macOS, retries, and draws at the size it gets | Black screen after `vid_restart`; the notch cut the top |
| `sv_fps` and `snaps` default to 60 | SG's server rate |
| A lightmap's unclamped `.hdr` copy is loaded when the map has one (`r_hdrLightmaps`) | Bright light kept its range (`misc/radiant/q3map2-hdr.patch` writes it) |

## Build on macOS

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DBUILD_GAME_NATIVE_DLL=ON -DBUILD_GAME_NACL=OFF
cmake --build build -j
```

`DAEMON_DIR=/path/to/daemon` builds against another engine tree instead of
the submodule. On Apple Silicon, Dæmon's libraries (SDL3, GLEW, OpenAL,
Nettle, GMP, Opus, Vorbis…) come from Homebrew.

## Build on Windows

Needs Visual Studio 2022 with "Desktop development with C++" (it includes
CMake) and Git for Windows. In a "x64 Native Tools Command Prompt":

```bat
git clone --recursive -b daemon/port https://github.com/emmanuel-aubertin/SmokinGuns.git
cd SmokinGuns
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
      -DBUILD_GAME_NATIVE_DLL=ON -DBUILD_GAME_NACL=OFF
cmake --build build --config RelWithDebInfo --parallel
```

The first configure downloads Dæmon's prebuilt libraries (SDL, OpenAL,
GLEW…) into `daemon/external_deps`. The programs land in `build\RelWithDebInfo\`
or `build\Release\` depending on the configuration; `run-windows.bat` looks
in `build\` and `build\Release\`, so build `--config Release` to use it as is.

## Game data and running

The 1.1 paks are loaded as legacy paks, under Dæmon package names:

```
<data folder>/smokinguns/
    sg-pak0_1.1.dpk           = sg_pak0.pk3
    included-fanpak0_1.1.dpk  = included_fanpak0.pk3
    baseq3.pak0_1.1.dpk       = baseq3/pak0.pk3
```

- **macOS:** links in `~/Games/SmokinGuns/daemon-pkg/smokinguns/`, then
  `./run-macos.sh` (see the script for `SG_DATA` and `SG_HOME`).
- **Windows:** copies (renamed as above) in
  `%USERPROFILE%\Games\SmokinGuns\daemon-pkg\smokinguns\`, then
  `run-windows.bat`. Settings go to `%APPDATA%\SmokinGuns-Daemon`.

Map packages under work (`sg-maps-dev-<map>.pk3`) go in the same
`smokinguns` folder; start them with `devmap br_<map>_dev`.

## Mapping (Windows)

[NetRadiant-custom](https://github.com/Garux/netradiant-custom/releases)
with the Smokin' Guns gamepack from `misc/radiant/`. Needs the Smokin' Guns
1.1 install (q3map2 reads its `.pk3` textures), the data folder above, and
Python with Pillow (`python -m pip install pillow`).

```bat
rem NetRadiant-custom unzipped in %LOCALAPPDATA%\Programs\netradiant-custom
powershell -ExecutionPolicy Bypass -File misc\radiant\install-radiant.ps1
```

A map under work is a legacy pak folder in the data folder, which Radiant,
q3map2 and the game all read as is:

```
<data folder>/smokinguns/sg-maps-dev-<name>.pk3dir/
    maps/br_<name>_dev.map     (and the .bsp, .tex, .aas, .ai beside it)
    textures/, scripts/        the map's own textures and shaders, if any
```

- `python misc\radiant\sg-devmap.py new br_<name>` makes the folder for a
  new map; `python misc\radiant\sg-devmap.py from br_durango` decompiles a
  1.1 map into `br_durango_dev.map` to edit it. The models baked into the
  BSP (barrels, plants…) come back as `misc_model` entities with `.obj`
  files in `models/br_durango_dev/` (`misc/radiant/sg-models.py`).
- In Radiant, pick the game "Smokin' Guns" and compile from the Build menu's
  `SG:` entries (`+ bots` also builds the `.aas`), then in the game
  `/devmap br_<name>_dev`.
- Every `SG:` entry ends with `sg-texfile.py`, which writes the map's `.tex`
  and numbers the BSP's shaders, as SG 1.1's own q3map2 did: the game reads
  the surface materials (bullet impacts, sounds, penetration) from it. The
  material comes from the texture's name: `wood_…`, `metal_…`, `stone_…`
  (see the script). A map takes at most 200 shaders.
- New textures and skies go in `sg2`, a pak folder shared by all maps
  (`<data folder>/smokinguns/sg2.pk3dir`, the "sg2" folder in Radiant's
  texture browser); the 1.1 textures are kept only for the old maps.
  `python misc\radiant\sg2-add.py texture <folder> wood_<name>` adds a PBR
  texture set (Poly Haven, ambientCG: colour, DirectX normal, `_arm`),
  `python misc\radiant\sg2-add.py sky <panorama.jpg> sky_<name>` a sky made
  from a tonemapped panorama (`--yaw` turns it, the sun follows).
  `devmap` only loads the map's own pak, so `run-windows.bat` loads `sg2`
  with `fs_extrapaks` when the folder exists; a server that runs maps
  using it needs `-set fs_extrapaks smokinguns/sg2` too.
- The entity list comes from the `QUAKED` comments in `code/game`
  (`misc/radiant/gen-entities.py`); run the install script again after
  changing them.

## Licences

The code is GPL v2 or later (`COPYING.txt`). Menu files and assets taken from
Unvanquished keep their licences, listed in
`pkg/smokinguns/sgpx_src.dpkdir/ui/README.md`. `ChangeLog` is the history of
Smokin' Guns up to 1.2.
