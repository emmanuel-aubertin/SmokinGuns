#!/usr/bin/env python3
"""Add a texture, a sky or a model to sg2, the shared pak of the new Smokin' Guns assets.

    <data>/smokinguns/sg2.pk3dir/
        textures/sg2/<name>.jpg, <name>_n.jpg, <name>_arm.jpg
        env/sg2/<sky>_rt.jpg ... _dn.jpg     (sky sides, out of Radiant's list)
        models/sg2/<name>.obj, .jpg, _n.jpg, _arm.jpg
        scripts/sg2.shader                   one shader per texture, sky, model

Radiant shows them in the texture browser's "sg2" folder; every map can use
them, and the game loads the folder as is (fs_legacypaks 1).

  python sg2-add.py texture <folder> <material>_<name> [--depth SCALE]
      a PBR texture set (Poly Haven, ambientCG...): the folder holds the
      colour (_diff, _color, _albedo), DirectX normal (_nor_dx, _normaldx),
      occlusion/roughness/metalness (_arm, or separate _ao, _roughness,
      _metalness images, joined into one) and displacement (_disp) images.
      The displacement is the heightMap of Daemon's relief mapping
      (r_reliefMapping 1, the graphics options' relief checkbox); --depth sets
      how deep this texture's relief is (the shader's depthScale), in place
      of the engine's r_reliefDepthScale (0.02). The name's first
      word is SG's material: metal wood cloth dirt glass plant sand snow
      stone water grass (bullet impacts, sounds, penetration).
  python sg2-add.py sky <panorama> sky_<name> [--sun-at DEG] [--sun N] [--skylight N]
      a 2:1 panorama (a Poly Haven .hdr, or a tonemapped .jpg), cut into a
      sky box by sg-sky.py; the sun's direction comes from the brightest
      spot. --sun-at turns the sky to put its sun there, --exposure (stops)
      makes an .hdr brighter or darker.
  python sg2-add.py model <folder> <material>_<name> [--tris N] [--size N] [--scale N]
      a glTF model with its textures (Poly Haven's "glTF" download, unzipped),
      for misc_model entities: models/sg2/<name>.obj. Blender joins its
      meshes and cuts them down to --tris triangles (4000) when they have
      more; the textures are shrunk to --size (2048). --scale is the map
      units per metre (32: the player, 56 units, is 1.75 m). --twosided for
      leaves and cloth seen from behind. The model does not block players:
      put clip brushes around it.

Adding a name that exists replaces its files and its shader.
"""

import argparse
import importlib.util
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_DATA = Path.home() / "Games" / "SmokinGuns" / "daemon-pkg"
MATERIALS = ("metal", "wood", "cloth", "dirt", "glass", "plant", "sand",
             "snow", "stone", "water", "grass")
# (our suffix, the source's names for it, in order of preference)
MAPS = (
    ("", ("diff", "diffuse", "color", "albedo", "basecolor", "col")),
    ("_n", ("nor_dx", "normaldx", "normal_dx", "nrm_dx")),
    ("_arm", ("arm", "orm")),
    ("_h", ("disp", "displacement", "height")),
)
IMAGE_EXTS = (".jpg", ".jpeg", ".png", ".tga")
HEADER = """\
// The new Smokin' Guns assets (misc/radiant/sg2-add.py writes this file).
// A texture's name starts with SG's material (wood_, stone_, dirt_...).
// A texture's maps go in one stage: Daemon reads physicalMap, heightMap and
// depthScale there only.
// normalMap: DirectX format (Daemon's default).
// physicalMap: occlusion, roughness, metalness (R, G, B).
// heightMap: white is high, for relief mapping (r_reliefMapping 1).
// depthScale: the relief's depth, in place of r_reliefDepthScale (0.02).
// q3map_sunExt: r g b intensity yaw elevation deviation samples
"""


def pak(data):
    return Path(data) / "smokinguns" / "sg2.pk3dir"


def set_shader(data, name, body, folder="textures"):
    """Add or replace the shader <folder>/sg2/<name> in sg2.shader."""
    script = pak(data) / "scripts" / "sg2.shader"
    script.parent.mkdir(parents=True, exist_ok=True)
    text = script.read_text(encoding="latin-1") if script.exists() else HEADER
    full = f"{folder}/sg2/{name}"
    block = f"{full}\n{{\n{body}}}\n"
    old = re.compile(rf"^{re.escape(full)}\s*\{{.*?^\}}\n?", re.S | re.M)
    text = old.sub(lambda m: block, text) if old.search(text) else text.rstrip("\n") + "\n\n" + block
    script.write_text(text, encoding="latin-1", newline="\n")


def find_map(folder, words):
    # .jpg first: Poly Haven's _disp .png is 16 bits
    images = sorted((p for p in Path(folder).rglob("*") if p.suffix.lower() in IMAGE_EXTS),
                    key=lambda p: IMAGE_EXTS.index(p.suffix.lower()))
    for w in words:
        for p in images:
            stem = p.stem.lower()
            # rocky_trail_02_nor_dx_1k, Ground054_4K-JPG_NormalDX
            if re.search(rf"(^|[_\-.]){re.escape(w)}([_\-.]|$)", stem.replace("-", "_")):
                return p
    return None


ROUGH = ("rough", "roughness")


def make_arm(folder, dest):
    """The _arm image from separate occlusion, roughness and metalness
    images (ambientCG): no occlusion is white, no metalness black."""
    from PIL import Image

    def grey(words, default):
        p = find_map(folder, words)
        if p is None:
            return None
        print(f"{p.name} -> {dest.name}")
        img = Image.open(p)
        if img.mode in ("I;16", "I;16B", "I"):
            img = img.point(lambda v: v / 256)
        return img.convert("L")

    r = grey(ROUGH, None)
    ao = grey(("ao", "ambientocclusion", "occlusion"), 255) or Image.new("L", r.size, 255)
    m = grey(("metal", "metalness", "metallic"), 0) or Image.new("L", r.size, 0)
    ao, m = ao.resize(r.size), m.resize(r.size)
    Image.merge("RGB", (ao, r, m)).save(dest, quality=92)
    return dest


def check_name(name):
    if name.split("_", 1)[0] not in MATERIALS or "_" not in name:
        sys.exit(f"the name starts with a material and _: {', '.join(m + '_' for m in MATERIALS)}")
    if not re.fullmatch(r"[a-z0-9_]+", name):
        sys.exit("use lower case letters, digits and _ in the name")


def cmd_texture(args):
    check_name(args.name)
    found = {suffix: find_map(args.folder, words) for suffix, words in MAPS}
    if found[""] is None:
        sys.exit(f"no colour image (_diff, _color...) in {args.folder}")
    out = pak(args.data) / "textures" / "sg2"
    out.mkdir(parents=True, exist_ok=True)
    lines = [f"\tqer_editorimage textures/sg2/{args.name}.jpg\n", "\t{\n"]
    if found["_arm"] is None and find_map(args.folder, ROUGH) is not None:
        found["_arm"] = make_arm(args.folder, out / f"{args.name}_arm.jpg")
    for suffix, src in found.items():
        if src is None:
            print(f"no {suffix[1:]} image, left out")
            continue
        dest = out / f"{args.name}{suffix}.jpg"
        if src == dest:  # made by make_arm
            print(f"-> {dest}")
        elif src.suffix.lower() in (".jpg", ".jpeg"):
            shutil.copyfile(src, dest)
            print(f"{src.name} -> {dest}")
        else:
            from PIL import Image
            img = Image.open(src)
            if img.mode in ("I;16", "I;16B", "I"):  # 16-bit greyscale
                img = img.point(lambda v: v / 256)
            img.convert("RGB").save(dest, quality=92)
            print(f"{src.name} -> {dest}")
        key = {"": "diffuseMap", "_n": "normalMap", "_arm": "physicalMap",
               "_h": "heightMap"}[suffix]
        lines.append(f"\t\t{key} textures/sg2/{args.name}{suffix}\n")
    if args.depth is not None and found["_h"] is not None:
        lines.append(f"\t\tdepthScale {args.depth:g}\n")
    lines.append("\t}\n")
    set_shader(args.data, args.name, "".join(lines))
    print(f"\nshader textures/sg2/{args.name} in {pak(args.data) / 'scripts' / 'sg2.shader'}")


def find_blender():
    found = shutil.which("blender")
    if found:
        return Path(found)
    roots = [Path(os.environ.get(v, "")) / "Blender Foundation"
             for v in ("ProgramFiles", "ProgramW6432") if os.environ.get(v)]
    exes = [e for r in roots for e in r.glob("Blender */blender.exe")]

    def version(e):
        return [int(n) for n in re.findall(r"\d+", e.parent.name)]
    return max(exes, key=version) if exes else None


def cmd_model(args):
    from PIL import Image
    check_name(args.name)
    gltfs = sorted(Path(args.folder).rglob("*.gltf")) + sorted(Path(args.folder).rglob("*.glb"))
    if len(gltfs) != 1:
        sys.exit(f"{len(gltfs)} .gltf or .glb files in {args.folder}: one is needed")
    blender = args.blender or find_blender()
    if blender is None:
        sys.exit("Blender is not found (--blender)")
    out = pak(args.data) / "models" / "sg2"
    out.mkdir(parents=True, exist_ok=True)
    shader = f"models/sg2/{args.name}"
    obj = out / f"{args.name}.obj"
    r = subprocess.run([str(blender), "--background", "--factory-startup",
                        "--python", str(HERE / "sg-model-blender.py"), "--",
                        str(gltfs[0]), str(obj), shader, f"{args.scale:g}", str(args.tris)],
                       capture_output=True, text=True, errors="replace")
    done = re.search(r"^SG-MODEL (\d+) (\d+) (.*)$", r.stdout, re.M)
    if r.returncode != 0 or not done or not obj.exists():
        sys.exit(f"Blender failed:\n{r.stdout[-2000:]}\n{r.stderr[-2000:]}")
    # q3map2 and Radiant take the material's name as the shader
    obj.with_suffix(".mtl").write_text(f"newmtl {shader}\nKd 1 1 1\n", encoding="latin-1")
    print(f"{gltfs[0].name} -> {obj}: {done.group(1)} triangles, {done.group(2)} kept,"
          f" {done.group(3)} units (width, depth, height)")

    # an OpenGL normal map (glTF's own) has its green upside down for Daemon
    maps = (("", MAPS[0][1], "diffuseMap", False),
            ("_n", MAPS[1][1], "normalMap", False),
            ("_n", ("nor_gl", "normalgl", "normal_gl", "normal", "nor"), "normalMap", True),
            ("_arm", MAPS[2][1], "physicalMap", False))
    lines, have = [f"\tqer_editorimage {shader}.jpg\n"], set()
    if args.twosided:
        lines.append("\tcull none\n")
    lines.append("\t{\n")
    for suffix, words, key, flip_green in maps:
        src = None if suffix in have else find_map(args.folder, words)
        if src is None:
            continue
        have.add(suffix)
        img = Image.open(src).convert("RGB")
        if max(img.size) > args.size:
            img.thumbnail((args.size, args.size), Image.LANCZOS)
        if flip_green:
            r_, g_, b_ = img.split()
            img = Image.merge("RGB", (r_, g_.point(lambda v: 255 - v), b_))
        dest = out / f"{args.name}{suffix}.jpg"
        img.save(dest, quality=92)
        print(f"{src.name} -> {dest} ({img.size[0]}x{img.size[1]})")
        lines.append(f"\t\t{key} {shader}{suffix}\n")
    if "" not in have:
        sys.exit(f"no colour image (_diff, _color...) in {args.folder}")
    lines.append("\t}\n")
    set_shader(args.data, args.name, "".join(lines), folder="models")
    print(f"\nshader {shader}; in Radiant: a misc_model entity, model {shader}.obj")


def cmd_sky(args):
    if not re.fullmatch(r"sky_[a-z0-9_]+", args.name):
        sys.exit("name the sky sky_<name>, lower case")
    spec = importlib.util.spec_from_file_location("sg_sky", HERE / "sg-sky.py")
    sky = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sky)
    lon, lat = sky.make_sky(args.panorama, pak(args.data) / "env" / "sg2", args.name,
                            yaw_deg=args.yaw, size=args.size, sun_at=args.sun_at,
                            exposure=args.exposure)
    set_shader(args.data, args.name, f"""\
	qer_editorimage env/sg2/{args.name}_rt.jpg
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm nodlight
	surfaceparm sky
	q3map_lightimage env/sg2/{args.name}_up.jpg
	q3map_lightmapFilterRadius 0 8
	q3map_sunExt 1 0.95 0.85 {args.sun:g} {lon:.0f} {lat:.0f} 2 32
	q3map_skyLight {args.skylight:g} 3
	skyparms env/sg2/{args.name} - -
""")
    print(f"\nshader textures/sg2/{args.name}: sun at {lon:.0f} degrees, {lat:.0f} up")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog=__doc__.split("\n\n", 1)[1],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", default=DEFAULT_DATA, type=Path,
                    help=f"the port's data folder (default {DEFAULT_DATA})")
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("texture", help="a PBR texture folder")
    p.add_argument("folder")
    p.add_argument("name", help="<material>_<name>, e.g. wood_peelingtimber")
    p.add_argument("--depth", type=float,
                   help="the relief's depth (default: the engine's r_reliefDepthScale, 0.02)")
    p.set_defaults(func=cmd_texture)
    p = sub.add_parser("model", help="a glTF model's folder")
    p.add_argument("folder")
    p.add_argument("name", help="<material>_<name>, e.g. wood_gothicbed")
    p.add_argument("--tris", type=int, default=4000, help="the most triangles to keep (default 4000)")
    p.add_argument("--size", type=int, default=2048, help="the textures' largest side (default 2048)")
    p.add_argument("--scale", type=float, default=32, help="map units per metre (default 32)")
    p.add_argument("--twosided", action="store_true", help="draw both sides (cull none)")
    p.add_argument("--blender", type=Path, help="blender.exe (default: the newest installed)")
    p.set_defaults(func=cmd_model)
    p = sub.add_parser("sky", help="a panorama")
    p.add_argument("panorama")
    p.add_argument("name", help="sky_<name>")
    p.add_argument("--yaw", type=float, default=0, help="turn the sky (degrees, counterclockwise)")
    p.add_argument("--size", type=int, help="side size in pixels (default: panorama width / 4)")
    p.add_argument("--sun-at", type=float, help="turn the sky so its sun is at this yaw (degrees)")
    p.add_argument("--exposure", type=float, default=0, help=".hdr: brighter (+1) or darker (-1), in stops")
    p.add_argument("--sun", type=float, default=120, help="the sun's intensity (default 120)")
    p.add_argument("--skylight", type=float, default=30, help="the sky's light (default 30)")
    p.set_defaults(func=cmd_sky)
    args = ap.parse_args()
    args.func(args)


if __name__ == "__main__":
    main()
