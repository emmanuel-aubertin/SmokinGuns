#!/usr/bin/env python3
"""Start a map under work for the Smokin' Guns Daemon port.

A map under work lives in its own legacy pak folder in the data folder,
next to the 1.1 paks:

    <data>/smokinguns/sg-maps-dev-<name>.pk3dir/maps/<map>_dev.map

Radiant opens it there, the build menu compiles the .bsp next to it, and
the game loads it as is (fs_legacypaks 1): /devmap <map>_dev.
Custom textures and shaders go in the same folder (textures/, scripts/).

  python sg-devmap.py new br_mymap
      an empty pak folder for a new map, br_mymap_dev.map to save from Radiant
  python sg-devmap.py from br_durango
      decompile the 1.1 map br_durango into br_durango_dev.map (with its .ai
      bot nodes). Its models (barrels, plants...) come back as misc_model
      .obj files in models/br_durango_dev/ (sg-models.py). The decompiled
      brushes are all structural and lose their original grouping: mark
      the detail brushes again for a fast -vis.
"""

import argparse
import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

HOME = Path.home()
DEFAULT_DATA = HOME / "Games" / "SmokinGuns" / "daemon-pkg"
DEFAULT_SG11 = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Smokin' Guns"
DEFAULT_Q3MAP2 = Path(os.environ.get("LOCALAPPDATA", HOME)) / "Programs" / "netradiant-custom" / "q3map2.exe"


def pak_dir(data, name):
    return Path(data) / "smokinguns" / f"sg-maps-dev-{name}.pk3dir"


def short_name(mapname):
    """br_durango -> durango (the pak's name)"""
    parts = mapname.split("_", 1)
    return parts[1] if len(parts) == 2 and parts[0] in ("br", "dm", "du") else mapname


def find_in_paks(data, path):
    """The file from the 1.1 paks (.dpk / .pk3) in the data folder."""
    folder = Path(data) / "smokinguns"
    for pak in sorted(folder.glob("*.dpk")) + sorted(folder.glob("*.pk3")):
        with zipfile.ZipFile(pak) as z:
            for n in z.namelist():
                if n.lower() == path.lower():
                    return z.read(n)
    return None


def cmd_new(args):
    if args.map.endswith("_dev"):
        sys.exit("give the map's name without _dev")
    maps = pak_dir(args.data, short_name(args.map)) / "maps"
    maps.mkdir(parents=True, exist_ok=True)
    print(f"Pak folder: {maps.parent}")
    print(f"In Radiant, save the new map as {maps / (args.map + '_dev.map')}")
    print(f"In the game: /devmap {args.map}_dev")


def cmd_from(args):
    src = args.map
    dev = f"{src}_dev"
    maps = pak_dir(args.data, short_name(src)) / "maps"
    out = maps / f"{dev}.map"
    if out.exists() and not args.force:
        sys.exit(f"{out} exists (--force to replace it)")

    bsp = find_in_paks(args.data, f"maps/{src}.bsp")
    if bsp is None:
        sys.exit(f"no maps/{src}.bsp in the paks of {Path(args.data) / 'smokinguns'}")
    maps.mkdir(parents=True, exist_ok=True)
    # Not <dev>.bsp: that is the map's own build, kept with --force
    tmp_bsp = maps / f"{dev}_decompile.bsp"
    tmp_bsp.write_bytes(bsp)

    # -modelclip: the models' collision brushes (they are skipped by default)
    r = subprocess.run([str(args.q3map2), "-game", "quake3",
                        "-fs_basepath", str(args.sg11), "-fs_basepath", str(args.data),
                        "-fs_game", "smokinguns", "-convert", "-format", "map", "-modelclip",
                        str(tmp_bsp)])
    converted = maps / f"{dev}_decompile_converted.map"
    if r.returncode != 0 or not converted.exists():
        tmp_bsp.unlink(missing_ok=True)
        sys.exit("q3map2 -convert failed")
    shutil.move(converted, out)

    # The models (misc_model) are baked into the BSP: put them back as .obj
    models = maps.parent / "models" / dev
    for old in list(models.glob("*.obj")) + list(models.glob("*.mtl")):
        old.unlink()
    # q3map2's generated lightmap shaders name the textures the models use
    shader_files = []
    folder = Path(args.data) / "smokinguns"
    for pak in sorted(folder.glob("*.dpk")) + sorted(folder.glob("*.pk3")):
        with zipfile.ZipFile(pak) as z:
            for n in z.namelist():
                if n.lower().startswith("scripts/q3map2_") and n.lower().endswith(".shader"):
                    f = maps / f"{dev}_decompile_{len(shader_files)}.shader"
                    f.write_bytes(z.read(n))
                    shader_files.append(f)
    r = subprocess.run([sys.executable, str(Path(__file__).with_name("sg-models.py")),
                        str(tmp_bsp), str(out), str(maps.parent), "--name", dev,
                        "--shaders", *map(str, shader_files)])
    tmp_bsp.unlink(missing_ok=True)
    for f in shader_files:
        f.unlink()
    if r.returncode != 0:
        sys.exit("sg-models.py failed: the map has no models")

    # The bot nodes, renamed with the map (the .aas is built again by the
    # build menu's "+ bots" entries).
    ai = find_in_paks(args.data, f"maps/{src}.ai")
    if ai is not None:
        (maps / f"{dev}.ai").write_bytes(ai)

    print(f"\nDecompiled into {out}")
    print(f"Open it in Radiant, compile it from the Build menu, then in the game: /devmap {dev}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog=__doc__.split("\n\n", 2)[2],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", default=DEFAULT_DATA, type=Path,
                    help=f"the port's data folder (default {DEFAULT_DATA})")
    ap.add_argument("--sg11", default=DEFAULT_SG11, type=Path,
                    help=f"the Smokin' Guns 1.1 install (default {DEFAULT_SG11})")
    ap.add_argument("--q3map2", default=DEFAULT_Q3MAP2, type=Path,
                    help=f"q3map2 (default {DEFAULT_Q3MAP2})")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("new", help="an empty pak folder for a new map")
    p.add_argument("map", help="the map's name, with its mode prefix: br_mymap, dm_mymap, du_mymap")
    p.set_defaults(func=cmd_new)
    p = sub.add_parser("from", help="decompile a 1.1 map to edit it")
    p.add_argument("map", help="the 1.1 map, e.g. br_durango")
    p.add_argument("--force", action="store_true", help="replace an existing .map")
    p.set_defaults(func=cmd_from)
    args = ap.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
