#!/usr/bin/env python3
"""Put back the models of a decompiled map as misc_model entities.

q3map2 bakes a map's models (misc_model: barrels, plants, furniture) into
the BSP as triangles, and "q3map2 -convert -format map" only gives back
brushes and patches: the models are lost. This takes the triangles that are
on no brush face from the BSP, cuts them into objects (triangles that touch), writes each
one as an .obj in the map's pak folder and adds a misc_model for it to the
.map. The triangles of a moving or breakable entity (func_static,
func_train...) stay one model, attached to it with "target", as q3map2
compiles misc_models whose target is a brush entity's targetname.

The brushes' own faces are recognised and skipped: the decompiled brushes
have them.
Decompile with -modelclip to keep the models' collision brushes.

  python sg-models.py <map.bsp> <decompiled.map> <pak folder> [--name N]

sg-devmap.py from runs it.
"""

import argparse
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

PLANAR = 1
TRIANGLE_SOUP = 3


class Bsp:
    def __init__(self, data):
        if data[:4] != b"IBSP":
            sys.exit("not a Quake 3 BSP")
        self.data = data

        def lump(i, size, fmt):
            ofs, length = struct.unpack_from("<ii", data, 8 + i * 8)
            return [struct.unpack_from(fmt, data, ofs + k * size) for k in range(length // size)]

        ofs, length = struct.unpack_from("<ii", data, 8)
        text = data[ofs:ofs + length].decode("latin-1")
        self.entities = [dict(re.findall(r'"([^"]*)"\s+"([^"]*)"', e))
                         for e in re.findall(r"\{([^{}]*)\}", text)]
        self.shaders = [s[0].split(b"\0")[0].decode("latin-1") for s in lump(1, 72, "<64sii")]
        self.planes = lump(2, 16, "<4f")
        self.models = lump(7, 40, "<6f4i")
        self.brushes = lump(8, 12, "<3i")
        self.sides = lump(9, 8, "<2i")
        self.verts = lump(10, 44, "<3f2f2f3f4B")
        self.indexes = [i[0] for i in lump(11, 4, "<i")]
        self.surfaces = lump(13, 104, "<12i12f2i")


def model_triangles(bsp, m):
    """The model m's triangles, brush faces included, and each one's surface:
    [(shader, [(xyz, st, normal) * 3])], [surface].

    A -meta compile merges a model's coplanar triangles into planar
    surfaces, like the brush faces: from_brushes() tells them apart.
    """
    first, count = bsp.models[m][6], bsp.models[m][7]
    tris, surface = [], []
    for si, s in enumerate(bsp.surfaces[first:first + count]):
        shader, _fog, kind, fv, nv, fi, ni = s[:7]
        if kind not in (PLANAR, TRIANGLE_SOUP):
            continue
        for k in range(fi, fi + ni, 3):
            tri = []
            for j in range(3):
                v = bsp.verts[fv + bsp.indexes[k + j]]
                tri.append((v[0:3], v[3:5], v[7:10]))
            tris.append((bsp.shaders[shader], tri))
            surface.append(si)
    return tris, surface


def is_visible_side(name):
    n = name.lower()
    return not (n.startswith("textures/common/") or "clip" in n or n == "noshader")


def brush_faces(bsp, m):
    """The model m's brushes: [(bbox, planes, visible side planes)]."""
    first, count = bsp.models[m][8], bsp.models[m][9]
    out = []
    for fs, ns, _shader in bsp.brushes[first:first + count]:
        planes = [bsp.planes[bsp.sides[k][0]] for k in range(fs, fs + ns)]
        visible = [bsp.planes[bsp.sides[k][0]] for k in range(fs, fs + ns)
                   if is_visible_side(bsp.shaders[bsp.sides[k][1]])]
        # axial planes give the bounds (Q3 brushes always have the 6 of them)
        lo, hi = [-1e9] * 3, [1e9] * 3
        for nx, ny, nz, d in planes:
            for a, n in enumerate((nx, ny, nz)):
                if abs(n) > 0.9999 and all(abs(o) < 1e-4 for b, o in enumerate((nx, ny, nz)) if b != a):
                    if n > 0:
                        hi[a] = min(hi[a], d)
                    else:
                        lo[a] = max(lo[a], -d)
        if visible:
            out.append(((lo, hi), planes, visible))
    return out


def from_brushes(tris, surface, brushes, eps=0.2):
    """Indexes of the triangles of the surfaces lying on a visible face of a
    brush: a surface is a brush's when most of its triangles are on one (a
    sliver can be off its plane, a model can touch a wall)."""
    grid = defaultdict(list)
    cell = 256
    for bi, ((lo, hi), _p, _v) in enumerate(brushes):
        for x in range(int(lo[0] // cell), int(hi[0] // cell) + 1):
            for y in range(int(lo[1] // cell), int(hi[1] // cell) + 1):
                grid[x, y].append(bi)
    found = set()
    for ti, (_shader, tri) in enumerate(tris):
        c = [sum(v[0][a] for v in tri) / 3 for a in range(3)]
        for bi in grid.get((int(c[0] // cell), int(c[1] // cell)), ()):
            (lo, hi), planes, visible = brushes[bi]
            if not all(lo[a] - eps <= c[a] <= hi[a] + eps for a in range(3)):
                continue
            on_face = any(all(abs(v[0][0] * nx + v[0][1] * ny + v[0][2] * nz - d) < eps for v in tri)
                          for nx, ny, nz, d in visible)
            if on_face and all(c[0] * nx + c[1] * ny + c[2] * nz - d < eps for nx, ny, nz, d in planes):
                found.add(ti)
                break
    total, on = defaultdict(int), defaultdict(int)
    for ti, s in enumerate(surface):
        total[s] += 1
        on[s] += ti in found
    return {ti for ti, s in enumerate(surface) if on[s] * 2 >= total[s]}


def objects(tris, gap=1.0):
    """Group the triangles into objects: touching, or with overlapping bounds."""
    parent = list(range(len(tris)))

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    def union(a, b):
        a, b = find(a), find(b)
        if a != b:
            parent[b] = a

    # triangles sharing a vertex position
    first = {}
    for ti, (_s, tri) in enumerate(tris):
        for v in tri:
            key = tuple(round(x, 1) for x in v[0])
            if key in first:
                union(first[key], ti)
            else:
                first[key] = ti
    groups = defaultdict(list)
    for ti in range(len(tris)):
        groups[find(ti)].append(ti)
    parts = list(groups.values())

    # then parts whose bounds overlap (a plant's leaves, a cart's wheels)
    def bounds(part):
        pts = [v[0] for ti in part for v in tris[ti][1]]
        return ([min(p[a] for p in pts) - gap for a in range(3)],
                [max(p[a] for p in pts) + gap for a in range(3)])
    merged = True
    while merged:
        merged = False
        boxes = [bounds(p) for p in parts]
        order = sorted(range(len(parts)), key=lambda i: boxes[i][0][0])
        taken = [False] * len(parts)
        out = []
        for n, i in enumerate(order):
            if taken[i]:
                continue
            taken[i] = True
            part, (lo, hi) = list(parts[i]), boxes[i]
            for j in order[n + 1:]:
                if boxes[j][0][0] > hi[0]:
                    break
                if not taken[j] and all(boxes[j][0][a] <= hi[a] and boxes[j][1][a] >= lo[a] for a in range(3)):
                    taken[j] = True
                    part += parts[j]
                    lo = [min(lo[a], boxes[j][0][a]) for a in range(3)]
                    hi = [max(hi[a], boxes[j][1][a]) for a in range(3)]
                    merged = True
            out.append(part)
        parts = out
    return parts


def write_obj(path, tris, centre, mtl):
    """An .obj with one group per shader, the vertices relative to centre.

    q3map2 and Radiant read .obj as Y up: (x, y, z) in the file is
    (x, -z, y) in the map, so the map's (X, Y, Z) is written (X, Z, -Y).
    """
    lines = ["# misc/radiant/sg-models.py", f"mtllib {mtl}", f"o {path.stem}"]
    v_lines, vt_lines, vn_lines, faces = [], [], [], defaultdict(list)
    n = 0
    for shader, tri in tris:
        idx = []
        # BSP triangles are clockwise seen from the front, .obj ones counterclockwise
        for xyz, st, normal in reversed(tri):
            n += 1
            x, y, z = (xyz[a] - centre[a] for a in range(3))
            v_lines.append("v %.4f %.4f %.4f" % (x, z, -y))
            vt_lines.append("vt %.6f %.6f" % (st[0], 1 - st[1]))
            vn_lines.append("vn %.5f %.5f %.5f" % (normal[0], normal[2], -normal[1]))
            idx.append(n)
        faces[shader].append("f " + " ".join(f"{i}/{i}/{i}" for i in idx))
    lines += v_lines + vt_lines + vn_lines
    for shader, fl in faces.items():
        lines.append(f"usemtl {shader}")
        lines += fl
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="latin-1")


def real_shader(name, editor_images):
    """q3map2's generated lightmap shaders (<map>/<md5>) -> the texture's own shader."""
    if re.fullmatch(r"[^/]+/[0-9A-Fa-f]{32}", name) and name.lower() in editor_images:
        return re.sub(r"\.(tga|jpg|png)$", "", editor_images[name.lower()], flags=re.I)
    return name


def generated_shaders(bsp_name, files):
    """<map>/<md5> -> qer_editorimage, from scripts/q3map2_<map>.shader."""
    images = {}
    for text in files:
        for m in re.finditer(r"^\s*(\S+/[0-9A-Fa-f]{32})\s*\{.*?qer_editorimage\s+(\S+)", text, re.S | re.M):
            images[m.group(1).lower()] = m.group(2)
    return images


def split_entities(text):
    """The .map's top-level entities: [(start, end)] of each { ... }."""
    out, depth, start, i = [], 0, 0, 0
    in_comment = False
    while i < len(text):
        c = text[i]
        if c == "/" and text.startswith("//", i):
            i = text.find("\n", i)
            if i < 0:
                break
            continue
        if c == '"':
            i = text.find('"', i + 1) + 1
            continue
        if c == "{":
            if depth == 0:
                start = i
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                out.append((start, i + 1))
        i += 1
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog=__doc__.split("\n\n", 1)[1],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("bsp", help="the compiled map (the one that was decompiled)")
    ap.add_argument("map", help="the decompiled .map, changed in place")
    ap.add_argument("pak", help="the pak folder (.pk3dir) the models go into")
    ap.add_argument("--name", help="models/<name>/ (default: the .map's name)")
    ap.add_argument("--shaders", nargs="*", default=[], help="q3map2_<map>.shader files")
    args = ap.parse_args()

    bsp = Bsp(Path(args.bsp).read_bytes())
    name = args.name or Path(args.map).stem
    pak = Path(args.pak)
    out_dir = pak / "models" / name
    rel = f"models/{name}"
    images = generated_shaders(name, [Path(s).read_text(encoding="latin-1") for s in args.shaders])

    map_path = Path(args.map)
    text = map_path.read_text(encoding="latin-1")
    spans = split_entities(text)
    if len(spans) != len(bsp.entities):
        sys.exit(f"{map_path.name} has {len(spans)} entities, the BSP {len(bsp.entities)}:"
                 " not decompiled from this BSP?")
    if re.search(r'"classname"\s+"misc_model"', text) and out_dir.exists():
        sys.exit(f"{map_path.name} already has misc_models: decompile it again first")

    new_ents, written, skipped, used = [], 0, 0, set()
    model_of = {int(e["model"][1:]): i for i, e in enumerate(bsp.entities)
                if e.get("model", "").startswith("*")}

    for m in range(len(bsp.models)):
        tris, surface = model_triangles(bsp, m)
        if not tris:
            continue
        drop = from_brushes(tris, surface, brush_faces(bsp, m))
        skipped += len(drop)
        tris = [(real_shader(s, images), t) for i, (s, t) in enumerate(tris) if i not in drop]
        if not tris:
            continue
        if m == 0:
            groups = objects(tris)
            target, base = None, (0.0, 0.0, 0.0)
        else:
            ent = bsp.entities[model_of[m]] if m in model_of else None
            if ent is None or not ent.get("targetname"):
                print(f"warning: *{m} has model triangles but no targetname, left out")
                continue
            groups = [list(range(len(tris)))]
            target = ent["targetname"]
            base = tuple(float(x) for x in ent.get("origin", "0 0 0").split())
        for g in groups:
            part = [tris[i] for i in g]
            pts = [v[0] for _s, t in part for v in t]
            centre = tuple(round((min(p[a] for p in pts) + max(p[a] for p in pts)) / 2) for a in range(3))
            written += 1
            file = f"{written:04d}.obj"
            write_obj(out_dir / file, part, centre, "shaders.mtl")
            used.update(s for s, _t in part)
            origin = " ".join("%g" % (centre[a] + base[a]) for a in range(3))
            keys = [("classname", "misc_model"), ("model", f"{rel}/{file}"), ("origin", origin)]
            if target:
                keys.append(("target", target))
            new_ents.append("{\n" + "".join(f'"{k}" "{v}"\n' for k, v in keys) + "}\n")

    # the materials are the shaders' names, which q3map2 and Radiant use
    if used:
        (out_dir / "shaders.mtl").write_text(
            "".join(f"newmtl {s}\nKd 1 1 1\n\n" for s in sorted(used)), encoding="latin-1")
    text = text.rstrip("\n") + "\n// models put back by sg-models.py\n" + "".join(new_ents)
    map_path.write_text(text, encoding="latin-1", newline="\n")
    print(f"{written} models in {out_dir}, {skipped} brush triangles skipped,"
          f" {len(new_ents)} misc_model added to {map_path.name}")


if __name__ == "__main__":
    main()
