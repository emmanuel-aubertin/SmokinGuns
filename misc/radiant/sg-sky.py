#!/usr/bin/env python3
"""Cut a panorama (equirectangular sky, 2:1) into a Quake 3 sky box.

Writes <out>/<name>_rt, _lf, _bk, _ft, _up, _dn .jpg for
"skyParms textures/<folder>/<name> - -", and prints the sun's direction
(the brightest spot) for q3map_sunExt.

  python sg-sky.py DaySky_4K.jpg <pak>.pk3dir/textures/sg_custom sky_day

The panorama's middle is the box's _rt side (east, +X in Radiant): turn
it with --yaw (degrees, counterclockwise seen from above), or put its sun
at a given direction with --sun-at.
A Radiance .hdr panorama (Poly Haven's HDRIs) is tonemapped here, its
brightness set by --exposure (in stops); the sun is then found exactly.
An .exr must be converted to .hdr or a tonemapped .jpg first.
Needs Pillow (pip install pillow).
"""

import argparse
import math
from pathlib import Path

from PIL import Image, ImageFilter

# Face -> (forward, right, up) in Quake coordinates (x east, y north, z up),
# from st_to_vec in Quake 3's tr_sky.c and the order of its sky suffixes.
FACES = {
    "rt": ((1, 0, 0), (0, -1, 0), (0, 0, 1)),
    "lf": ((-1, 0, 0), (0, 1, 0), (0, 0, 1)),
    "bk": ((0, 1, 0), (1, 0, 0), (0, 0, 1)),
    "ft": ((0, -1, 0), (-1, 0, 0), (0, 0, 1)),
    "up": ((0, 0, 1), (0, -1, 0), (-1, 0, 0)),
    "dn": ((0, 0, -1), (0, -1, 0), (1, 0, 0)),
}


def sample(px, w, h, u, v):
    """Bilinear sample at u (wraps around) and v (clamped), in pixels."""
    x0 = math.floor(u)
    y0 = min(max(math.floor(v), 0), h - 1)
    y1 = min(y0 + 1, h - 1)
    fx, fy = u - x0, min(max(v - y0, 0.0), 1.0)
    x0 %= w
    x1 = (x0 + 1) % w
    a, b, c, d = px[x0, y0], px[x1, y0], px[x0, y1], px[x1, y1]
    return tuple(round((a[i] * (1 - fx) + b[i] * fx) * (1 - fy) + (c[i] * (1 - fx) + d[i] * fx) * fy)
                 for i in range(3))


def face(px, w, h, size, axes, yaw):
    fwd, right, up = axes
    out = Image.new("RGB", (size, size))
    op = out.load()
    for j in range(size):
        t = 1 - 2 * (j + 0.5) / size  # +1 at the top
        for i in range(size):
            s = 2 * (i + 0.5) / size - 1  # +1 on the right
            x = fwd[0] + s * right[0] + t * up[0]
            y = fwd[1] + s * right[1] + t * up[1]
            z = fwd[2] + s * right[2] + t * up[2]
            lon = math.atan2(y, x) - yaw
            lat = math.atan2(z, math.hypot(x, y))
            # looking along +X is the panorama's middle, turning right
            # (clockwise) moves right in the panorama
            u = (0.5 - lon / (2 * math.pi)) * w
            v = (0.5 - lat / math.pi) * h
            op[i, j] = sample(px, w, h, u - 0.5, v - 0.5)
    return out


def read_hdr(path):
    """A Radiance RGBE .hdr: (width, height, rows of bytearrays r, g, b, e)."""
    data = Path(path).read_bytes()
    if not data.startswith((b"#?RADIANCE", b"#?RGBE")):
        raise SystemExit(f"{path}: not a Radiance .hdr")
    pos = data.index(b"\n\n") + 2
    end = data.index(b"\n", pos)
    dims = data[pos:end].split()
    pos = end + 1
    if dims[0] != b"-Y" or dims[2] != b"+X":
        raise SystemExit(f"{path}: unsupported orientation {dims}")
    h, w = int(dims[1]), int(dims[3])
    rows = []
    for _ in range(h):
        if data[pos] == 2 and data[pos + 1] == 2 and (data[pos + 2] << 8 | data[pos + 3]) == w:
            pos += 4
            chans = []
            for _c in range(4):
                ch = bytearray()
                while len(ch) < w:
                    n = data[pos]
                    if n > 128:
                        ch += bytes((data[pos + 1],)) * (n - 128)
                        pos += 2
                    else:
                        ch += data[pos + 1:pos + 1 + n]
                        pos += 1 + n
                chans.append(ch)
            rows.append(chans)
        else:  # flat (uncompressed) scanline
            flat = data[pos:pos + 4 * w]
            pos += 4 * w
            rows.append([bytearray(flat[c::4]) for c in range(4)])
    return w, h, rows


def tonemap_hdr(path, exposure=0.0):
    """Tonemap an .hdr: (PIL image, the sun's (x, y) in the panorama or None)."""
    w, h, rows = read_hdr(path)
    # exposure from the log-average luminance of the upper half (the sky)
    logs, n = 0.0, 0
    for y in range(0, h // 2, 4):
        r, g, b, e = rows[y]
        for x in range(0, w, 4):
            if e[x]:
                lum = (0.2126 * r[x] + 0.7152 * g[x] + 0.0722 * b[x]) * 2.0 ** (e[x] - 136)
                logs += math.log(lum + 1e-6)
                n += 1
    avg = math.exp(logs / max(n, 1))
    scale = 0.25 / avg * 2.0 ** exposure

    def curve(v):  # ACES fit (Narkowicz), then sRGB
        v *= scale
        v = (v * (2.51 * v + 0.03)) / (v * (2.43 * v + 0.59) + 0.14)
        v = min(max(v, 0.0), 1.0)
        return round(255 * (12.92 * v if v <= 0.0031308 else 1.055 * v ** (1 / 2.4) - 0.055))
    # every (mantissa, exponent) pair -> 0..255
    lut = [curve(m * 2.0 ** (ex - 136)) if ex else 0 for ex in range(256) for m in range(256)]

    img = Image.new("RGB", (w, h))
    out = bytearray()
    for r, g, b, e in rows:
        er = [ex << 8 for ex in e]
        lr = bytes(lut[k | m] for k, m in zip(er, r))
        lg = bytes(lut[k | m] for k, m in zip(er, g))
        lb = bytes(lut[k | m] for k, m in zip(er, b))
        row = bytearray(3 * w)
        row[0::3], row[1::3], row[2::3] = lr, lg, lb
        out += row
    img.frombytes(bytes(out))

    # the sun: the brightest pixels of the upper half, from the real values
    top_e = max(max(rows[y][3]) for y in range(h // 2))
    best = []
    for y in range(h // 2):
        r, g, b, e = rows[y]
        for x in range(w):
            if e[x] >= top_e - 1:
                best.append(((0.2126 * r[x] + 0.7152 * g[x] + 0.0722 * b[x]) * 2.0 ** (e[x] - 136), x, y))
    peak = max(v for v, _, _ in best)
    spot = [(x, y) for v, x, y in best if v >= peak / 2]
    return img, spot


def spot_direction(spot, w, h):
    """(lon, lat) in degrees of a set of panorama pixels, yaw 0."""
    # mean of the angles, so a spot across the panorama's edge stays whole
    ang = [2 * math.pi * (x + 0.5) / w for x, _ in spot]
    x = (math.atan2(sum(map(math.sin, ang)), sum(map(math.cos, ang))) % (2 * math.pi)) / (2 * math.pi) * w - 0.5
    y = sum(y for _, y in spot) / len(spot)
    return (0.5 - (x + 0.5) / w) * 360, (0.5 - (y + 0.5) / h) * 180


def find_sun(img):
    """The middle of the brightest pixels of the upper half."""
    grey = img.convert("L").filter(ImageFilter.GaussianBlur(1))
    w, h = grey.size
    px = grey.load()
    top = max(px[x, y] for y in range(h // 2) for x in range(w))
    spot = [(x, y) for y in range(h // 2) for x in range(w) if px[x, y] >= top - 2]
    return spot_direction(spot, w, h)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog=__doc__.split("\n\n", 1)[1],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("panorama")
    ap.add_argument("out", help="the textures folder to write to")
    ap.add_argument("name", help="the sky's name, e.g. sky_day")
    ap.add_argument("--size", type=int, help="face size in pixels (default: panorama width / 4)")
    ap.add_argument("--yaw", type=float, default=0, help="turn the sky (degrees, counterclockwise)")
    ap.add_argument("--sun-at", type=float, help="turn the sky so its sun is at this yaw (degrees)")
    ap.add_argument("--exposure", type=float, default=0, help=".hdr: brighter (+1) or darker (-1), in stops")
    ap.add_argument("--quality", type=int, default=92, help="JPEG quality")
    args = ap.parse_args()

    lon, lat = make_sky(args.panorama, args.out, args.name, args.yaw, args.size, args.quality,
                        args.sun_at, args.exposure)
    print(f"  q3map_sunExt 1 0.95 0.85 <intensity> {lon:.0f} {lat:.0f} 2 32")


def make_sky(panorama, out, name, yaw_deg=0, size=None, quality=92, sun_at=None, exposure=0.0):
    """Write the six sides; return the sun's (yaw, elevation) in degrees."""
    if Path(panorama).suffix.lower() == ".hdr":
        print(f"tonemapping {panorama}...")
        img, spot = tonemap_hdr(panorama, exposure)
        sun = spot_direction(spot, *img.size)
    else:
        img = Image.open(panorama).convert("RGB")
        sun = find_sun(img)
    if sun_at is not None:
        yaw_deg = sun_at - sun[0]
    w, h = img.size
    if abs(w - 2 * h) > 2:
        print(f"warning: {w}x{h} is not 2:1, is it an equirectangular panorama?")
    size = size or max(64, 2 ** round(math.log2(w / 4)))
    yaw = math.radians(yaw_deg)
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    px = img.load()
    for suffix, axes in FACES.items():
        path = out / f"{name}_{suffix}.jpg"
        face(px, w, h, size, axes, yaw).save(path, quality=quality)
        print(f"wrote {path} ({size}x{size})")
    lon, lat = (sun[0] + yaw_deg) % 360, sun[1]
    print(f"\nsun (brightest spot): {lon:.0f} degrees around, {lat:.0f} degrees up")
    return lon, lat


if __name__ == "__main__":
    main()
