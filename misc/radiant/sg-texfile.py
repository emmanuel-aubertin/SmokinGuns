#!/usr/bin/env python3
"""Make a q3map2 .bsp usable by Smokin' Guns: write maps/<map>.tex and number
the BSP's shaders.

Smokin' Guns 1.1 compiled its maps with a patched q3map2 that:
  - wrote maps/<map>.tex: for each shader of the BSP, its surface flags plus
    the SG material (wood, metal, sand...) and the texture's average colour;
  - stored each shader's index in the BSP in place of its surface flags.
The game reads a trace's surface flags as that index and looks the real
flags up in the .tex file (trap_Trace_New in g_main.cpp, CG_ParseTexFile in
cg_players.cpp): bullet impacts, sounds, debris colours and wall
penetration all depend on it. A BSP from a stock q3map2 has neither, so run
this after every compile (bsp, vis and light).

The material comes from the start of the texture's name, as in SG 1.1:
textures/sg_wood1/wood_crate1 -> wood, textures/x/metal_roof -> metal.

Usage: python sg-texfile.py <map.bsp or map.map> [--fs <dir>]... [--aas <mbspc>]
The textures are looked up in the folder that holds the map's pak
(.../smokinguns/ when the map is in .../smokinguns/<pak>.pk3dir/maps/), in
its .pk3/.dpk files and .pk3dir/.dpkdir folders, and in each --fs folder.
Needs Pillow for the colours (pip install pillow); without it they are white.
"""

import argparse
import io
import re
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

try:
    from PIL import Image, ImageStat
except ImportError:
    Image = None

# code/qcommon/surfaceflags.h
MATERIALS = {
    "metal": 0x1000, "wood": 0x80000, "cloth": 0x100000, "dirt": 0x200000,
    "glass": 0x400000, "plant": 0x800000, "sand": 0x1000000,
    "snow": 0x2000000, "stone": 0x4000000, "water": 0x8000000,
    "grass": 0x10000000,
}
MATERIAL_NAME = re.compile(r"([a-z]+)_")

BSP_SHADERS_LUMP = 1
SHADER_SIZE = 72  # char name[64]; int surfaceFlags; int contentFlags;
IMAGE_EXTS = (".tga", ".jpg", ".png", ".jpeg")
# code/game/bg_public.h: the game's shaderInfo[] size and .tex buffer size
MAX_BRUSHSIDES = 200
MAX_TEXINFOFILE = 10000


class Files:
    """The files of a set of paks, later ones winning, like the game."""

    def __init__(self):
        self.files = {}  # lower-case path -> (zip or folder, real path)

    def add_folder(self, folder):
        folder = Path(folder)
        if not folder.is_dir():
            return
        for p in sorted(folder.iterdir(), key=lambda p: p.name.lower()):
            suffix = p.suffix.lower()
            if p.is_file() and suffix in (".pk3", ".dpk"):
                try:
                    z = zipfile.ZipFile(p)
                except zipfile.BadZipFile:
                    print(f"warning: can't read {p}", file=sys.stderr)
                    continue
                for name in z.namelist():
                    if not name.endswith("/"):
                        self.files[name.lower()] = (z, name)
            elif p.is_dir() and suffix in (".pk3dir", ".dpkdir"):
                for f in p.rglob("*"):
                    if f.is_file():
                        rel = f.relative_to(p).as_posix()
                        self.files[rel.lower()] = (None, f)

    def read(self, path):
        entry = self.files.get(path.lower())
        if entry is None:
            return None
        z, real = entry
        return z.read(real) if z else Path(real).read_bytes()

    def names(self, prefix, suffix):
        return [n for n in self.files if n.startswith(prefix) and n.endswith(suffix)]


def shader_images(files):
    """Shader name -> the image Radiant would show for it."""
    images = {}
    block = re.compile(r"^\s*([^\s{}]+)\s*\{(.*?)^\}", re.S | re.M)
    for script in files.names("scripts/", ".shader"):
        text = files.read(script).decode("latin-1")
        text = re.sub(r"//[^\n]*", "", text)
        for m in block.finditer(text):
            name, body = m.group(1).lower(), m.group(2)
            img = re.search(r"qer_editorimage\s+(\S+)", body, re.I)
            if not img:
                img = re.search(r"^\s*(?:clamp|anim)?map\s+(?:[\d.]+\s+)?([^\s$]\S*)", body, re.I | re.M)
            if img and name not in images:
                images[name] = img.group(1)
    return images


def load_image(files, path):
    stem = re.sub(r"\.(tga|jpg|jpeg|png)$", "", path, flags=re.I)
    for ext in IMAGE_EXTS:
        data = files.read(stem + ext)
        if data:
            try:
                return Image.open(io.BytesIO(data)).convert("RGB")
            except Exception:
                return None
    return None


def average_colour(files, images, shader):
    """The texture's average colour, scaled so the brightest channel is 1."""
    # No colour for the tool shaders (caulk, clip...), as in SG 1.1
    if Image is None or shader.lower().startswith("textures/common/"):
        return (1.0, 1.0, 1.0)
    img = load_image(files, shader) or (
        load_image(files, images[shader.lower()]) if shader.lower() in images else None)
    if img is None:
        return (1.0, 1.0, 1.0)
    img.thumbnail((64, 64))
    avg = ImageStat.Stat(img).mean
    top = max(avg)
    return tuple(c / top for c in avg) if top > 0 else (1.0, 1.0, 1.0)


def tex_numbered(bsp):
    """True when the BSP's shader flags are already 0, 1, 2..."""
    ofs, length = struct.unpack_from("<ii", bsp, 8 + BSP_SHADERS_LUMP * 8)
    return all(struct.unpack_from("<i", bsp, ofs + i * SHADER_SIZE + 64)[0] == i
               for i in range(length // SHADER_SIZE))


def material(shader):
    m = MATERIAL_NAME.match(shader.rsplit("/", 1)[-1].lower())
    return MATERIALS.get(m.group(1), 0) if m else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("map", help="the .bsp (or the .map next to it)")
    ap.add_argument("--fs", action="append", default=[], help="another folder of paks")
    ap.add_argument("--aas", metavar="MBSPC",
                    help="also build the bots' .aas file with this mbspc (before the shaders"
                         " are numbered: mbspc needs the real surface flags)")
    args = ap.parse_args()

    bsp_path = Path(args.map).with_suffix(".bsp")
    tex_path = bsp_path.with_suffix(".tex")
    bsp = bytearray(bsp_path.read_bytes())

    if args.aas:
        if tex_path.exists() and tex_numbered(bsp):
            sys.exit(f"{bsp_path.name}: shaders already numbered, compile the BSP again"
                     " before building the .aas")
        # mbspc takes a path with ".pk3" in it (our .pk3dir folders) for a
        # zip file: give it the bare file name, from the map's folder.
        r = subprocess.run([args.aas, "-forcesidesvisible", "-optimize",
                            "-bsp2aas", bsp_path.name], cwd=bsp_path.parent)
        if r.returncode != 0 or not bsp_path.with_suffix(".aas").exists():
            sys.exit("mbspc failed: no .aas")
        (bsp_path.parent / "bspc.log").unlink(missing_ok=True)
    if bsp[:4] != b"IBSP":
        sys.exit(f"{bsp_path}: not a Quake 3 BSP")

    ofs, length = struct.unpack_from("<ii", bsp, 8 + BSP_SHADERS_LUMP * 8)
    count = length // SHADER_SIZE
    if count > MAX_BRUSHSIDES:
        sys.exit(f"{bsp_path}: {count} shaders, the game reads {MAX_BRUSHSIDES} at most"
                 " (MAX_BRUSHSIDES in code/game/bg_public.h): use fewer textures")
    shaders = []
    for i in range(count):
        name, sflags, cflags = struct.unpack_from("<64sii", bsp, ofs + i * SHADER_SIZE)
        shaders.append((name.split(b"\0")[0].decode("latin-1"), sflags))

    # Already numbered (the tool ran after this compile): nothing to do.
    if tex_numbered(bsp) and count > 1:
        if tex_path.exists():
            print(f"{bsp_path.name}: shaders already numbered, {tex_path.name} kept")
            return
        sys.exit(f"{bsp_path.name}: shaders already numbered but no {tex_path.name}:"
                 " compile the BSP again")

    # The folder that holds the map's pak: .../smokinguns/<pak>.pk3dir/maps/x.bsp
    files = Files()
    pak_dir = bsp_path.parent.parent
    if pak_dir.suffix.lower() in (".pk3dir", ".dpkdir"):
        files.add_folder(pak_dir.parent)
    for d in args.fs:
        files.add_folder(d)
    images = shader_images(files)
    if Image is None:
        print("warning: Pillow is not installed, the colours will be white", file=sys.stderr)

    lines = ["TEXFILE", str(count)]
    missing = 0
    for i, (name, sflags) in enumerate(shaders):
        flags = sflags | material(name)
        rgb = average_colour(files, images, name)
        if rgb == (1.0, 1.0, 1.0) and not name.lower().startswith(("textures/common/", "noshader")):
            missing += 1
        lines.append(f"{flags} {rgb[0]:f} {rgb[1]:f} {rgb[2]:f}")
        struct.pack_into("<i", bsp, ofs + i * SHADER_SIZE + 64, i)

    text = "\n".join(lines) + "\n"
    if len(text) >= MAX_TEXINFOFILE:
        sys.exit(f"{tex_path.name} would be {len(text)} bytes, the game reads {MAX_TEXINFOFILE - 1} at most")
    tex_path.write_text(text, encoding="latin-1", newline="\n")
    bsp_path.write_bytes(bsp)
    note = f", {missing} without a colour (texture not found)" if missing else ""
    print(f"{bsp_path.name}: {count} shaders numbered, {tex_path.name} written{note}")


if __name__ == "__main__":
    main()
