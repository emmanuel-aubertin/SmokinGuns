#!/usr/bin/env python3
"""Generate the sprite textures of the Smokin' Guns effects (muzzle flash,
smoke, tracers, dynamite explosion, molotov fire).

Everything is procedural, so the textures carry no third-party artwork and
can be regenerated or retuned from this file:

    python3 misc/fx/gen_fx_textures.py [output folder]

The default output folder is pkg/smokinguns/sgpx_src.dpkdir/gfx/fx. The
shaders that use the textures are in scripts/fx.shader of that package.
Needs numpy and Pillow.
"""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OUT = os.path.join(HERE, '..', '..', 'pkg', 'smokinguns',
                           'sgpx_src.dpkdir', 'gfx', 'fx')


def noise(size, cells, rng):
    """Smooth value noise in [0,1]: a random grid, upsampled with a bicubic filter."""
    w, h = size
    grid = rng.random((max(2, int(cells * h / max(w, h)) + 2), max(2, int(cells * w / max(w, h)) + 2)))
    img = Image.fromarray((grid * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC)
    return np.asarray(img, dtype=np.float32) / 255.0


def fbm(size, cells, rng, octaves=5, gain=0.5):
    """Several octaves of value noise, normalised to [0,1]."""
    total = np.zeros((size[1], size[0]), dtype=np.float32)
    amp, norm = 1.0, 0.0
    for _ in range(octaves):
        total += amp * noise(size, cells, rng)
        norm += amp
        amp *= gain
        cells *= 2
    total /= norm
    lo, hi = total.min(), total.max()
    return (total - lo) / (hi - lo + 1e-6)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def coords(size):
    """x and y in [-1,1], radius and angle."""
    w, h = size
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    x = (x + 0.5) / w * 2.0 - 1.0
    y = (y + 0.5) / h * 2.0 - 1.0
    return x, y, np.sqrt(x * x + y * y), np.arctan2(y, x)


# black -> dark red -> orange -> yellow -> near white
HEAT = np.array([
    [0.00, 0.00, 0.00, 0.00],
    [0.20, 0.35, 0.03, 0.00],
    [0.45, 0.95, 0.28, 0.02],
    [0.70, 1.00, 0.68, 0.16],
    [0.88, 1.00, 0.92, 0.55],
    [1.00, 1.00, 1.00, 0.92],
], dtype=np.float32)


def heat(h):
    h = np.clip(h, 0.0, 1.0)
    return np.stack([np.interp(h, HEAT[:, 0], HEAT[:, c]) for c in (1, 2, 3)], axis=-1)


def save(path, rgb, alpha):
    rgba = np.concatenate([np.clip(rgb, 0, 1), np.clip(alpha, 0, 1)[..., None]], axis=-1)
    Image.fromarray((rgba * 255.0 + 0.5).astype(np.uint8), 'RGBA').save(path, optimize=True)


def smoke(rng, size=256):
    """A billowing puff: alpha blended, lit a little from above."""
    s = (size, size)
    x, y, r, _ = coords(s)
    warp = fbm(s, 3, rng) - 0.5
    lumps = fbm(s, 5, rng)
    wisps = fbm(s, 9, rng, octaves=4)
    rr = r + warp * 0.55
    alpha = smoothstep(0.92, 0.18, rr) * (0.35 + 0.65 * lumps) * (0.7 + 0.3 * wisps)
    alpha = np.clip(alpha * 1.55, 0.0, 1.0)
    alpha *= smoothstep(1.0, 0.8, r)          # nothing may touch the border
    shade = 0.78 + 0.22 * lumps - 0.16 * (y * 0.5 + 0.5) + 0.06 * wisps
    rgb = np.repeat(shade[..., None], 3, axis=-1)
    return rgb, alpha ** 1.15


def flash_core(rng, size=256):
    """Front view of a muzzle flash: a hot core with uneven spikes. Additive."""
    s = (size, size)
    x, y, r, ang = coords(s)
    glow = np.exp(-(r / 0.16) ** 2) * 1.25 + np.exp(-(r / 0.42) ** 2) * 0.34
    spikes = np.zeros_like(r)
    for _ in range(11):
        a0 = rng.uniform(-np.pi, np.pi)
        width = rng.uniform(0.045, 0.13)
        length = rng.uniform(0.28, 0.72)
        d = np.angle(np.exp(1j * (ang - a0)))
        spikes += np.exp(-(d / width) ** 2) * np.exp(-r / (length * 0.42)) * rng.uniform(0.55, 1.0)
    breakup = 0.6 + 0.4 * fbm(s, 10, rng, octaves=3)
    h = (glow + spikes * 0.95 * breakup) * smoothstep(1.0, 0.72, r)
    h = np.clip(h, 0, 1)
    return heat(h), h


def flash_tongue(rng, size=(256, 128)):
    """Side view of a muzzle flash: a tongue of fire along +x, starting at the
    left edge (the muzzle). Additive."""
    x, y, _, _ = coords(size)
    u = x * 0.5 + 0.5
    n = fbm(size, 7, rng)
    fine = fbm(size, 16, rng, octaves=3)
    # thin at the muzzle, widest a third of the way, then a ragged point
    width = 0.10 + 0.62 * np.sin(np.pi * np.clip(u, 0, 1) ** 0.62) ** 1.25
    width *= 0.72 + 0.56 * n
    body = np.exp(-(y / np.maximum(width, 1e-3)) ** 2 * 2.4)
    along = smoothstep(0.0, 0.05, u) * smoothstep(1.0, 0.42 + 0.34 * n, u)
    core = np.exp(-(y / 0.13) ** 2) * smoothstep(0.75, 0.0, u)
    h = body * along * (0.5 + 0.5 * fine) + core * 0.8
    h *= smoothstep(1.0, 0.85, np.abs(y))
    h = np.clip(h * 1.15, 0, 1)
    return heat(h), h


def glow(size=128):
    """Soft round halo, used as a cheap bloom around hot things. Additive."""
    _, _, r, _ = coords((size, size))
    h = np.clip(np.exp(-(r / 0.36) ** 2) * smoothstep(1.0, 0.55, r), 0, 1)
    rgb = np.repeat(h[..., None], 3, axis=-1)
    return rgb, h


def spark(size=64):
    """A hot point with a short halo. Additive."""
    _, _, r, _ = coords((size, size))
    h = np.clip(np.exp(-(r / 0.16) ** 2) * 1.3 + np.exp(-(r / 0.45) ** 2) * 0.4, 0, 1)
    h *= smoothstep(1.0, 0.7, r)
    return heat(0.45 + 0.55 * h) * h[..., None], h


def streak(size=(256, 32)):
    """Tracer and flying spark: bright head at the right end, tail fading to
    the left. Additive."""
    x, y, _, _ = coords(size)
    u = x * 0.5 + 0.5
    tail = u ** 2.2 * smoothstep(1.0, 0.93, u)
    head = np.exp(-((u - 0.93) / 0.05) ** 2)
    profile = np.exp(-(y / 0.34) ** 2) * smoothstep(1.0, 0.75, np.abs(y))
    core = np.exp(-(y / 0.12) ** 2)
    h = np.clip((tail * 0.75 + head) * profile + tail * core * 0.5, 0, 1)
    rgb = heat(0.55 + 0.45 * np.clip(tail * core + head, 0, 1))
    return rgb, h


def tracer(size=(256, 32)):
    """A bullet in flight: a broad warm streak with a white core, brightest at
    the head (right end). Wider and stronger than the spark streak: it has
    to read at a hundred metres. Additive."""
    x, y, _, _ = coords(size)
    u = x * 0.5 + 0.5
    tail = (0.25 + 0.75 * u ** 1.6) * smoothstep(0.0, 0.12, u) * smoothstep(1.0, 0.95, u)
    head = np.exp(-((u - 0.94) / 0.045) ** 2)
    profile = np.exp(-(y / 0.55) ** 2) * smoothstep(1.0, 0.8, np.abs(y))
    core = np.exp(-(y / 0.22) ** 2)
    alpha = np.clip(tail * profile + head * profile + tail * core * 0.6, 0, 1)
    white = np.clip(core * (0.35 + 0.65 * u) + head, 0, 1)[..., None]
    rgb = (1.0 - white) * np.array([1.0, 0.62, 0.28], dtype=np.float32) + white * np.array([1.0, 0.97, 0.86], dtype=np.float32)
    return rgb, alpha


def fireball(rng, size=256):
    """A burning cloud for explosions. Additive with alpha."""
    s = (size, size)
    x, y, r, _ = coords(s)
    warp = fbm(s, 3, rng) - 0.5
    cells = fbm(s, 6, rng)
    fine = fbm(s, 14, rng, octaves=3)
    rr = r + warp * 0.5
    shape = smoothstep(0.9, 0.15, rr) * smoothstep(1.0, 0.8, r)
    # dark veins between bright cells, hotter towards the middle
    h = shape * (0.3 + 0.95 * cells ** 1.4) * (0.75 + 0.25 * fine) + 0.35 * np.exp(-(r / 0.3) ** 2)
    h = np.clip(h, 0, 1)
    alpha = np.clip(shape * (0.45 + 0.55 * cells), 0, 1)
    return heat(h), alpha


def flame(rng, size=(128, 256)):
    """One flame, base at the bottom, tip at the top. Additive with alpha."""
    x, y, _, _ = coords(size)
    v = 1.0 - (y * 0.5 + 0.5)                 # 0 at the base, 1 at the tip
    n = fbm(size, 5, rng)
    fine = fbm(size, 12, rng, octaves=3)
    sway = (fbm(size, 3, rng) - 0.5) * 0.7 * v
    xx = x - sway
    # teardrop: round base, long ragged tip
    width = 0.95 * np.sin(np.pi * np.clip(v * 0.92 + 0.08, 0, 1) ** 0.55) ** 0.9 * (1.0 - 0.45 * v)
    width *= 0.7 + 0.6 * n
    body = np.exp(-(xx / np.maximum(width, 1e-3)) ** 2 * 2.2)
    along = smoothstep(0.0, 0.07, v) * smoothstep(1.0, 0.35 + 0.5 * n, v)
    h = body * along * (0.55 + 0.45 * fine)
    # hottest low in the middle, cooling to red at the tip and the sides
    h = h * (1.0 - 0.5 * v) + 0.35 * np.exp(-(xx / 0.32) ** 2) * np.exp(-((v - 0.2) / 0.22) ** 2)
    h *= smoothstep(1.0, 0.82, np.abs(x))
    h = np.clip(h * 1.2, 0, 1)
    return heat(h), np.clip(h * 1.3, 0, 1)


def ring(rng, size=256):
    """Shock wave: a thin broken ring. Alpha blended, tinted by the code."""
    s = (size, size)
    _, _, r, _ = coords(s)
    n = fbm(s, 8, rng)
    band = np.exp(-((r - 0.8) / 0.055) ** 2) + 0.35 * np.exp(-((r - 0.72) / 0.14) ** 2) * smoothstep(0.82, 0.6, r)
    alpha = np.clip(band * (0.45 + 0.55 * n), 0, 1) * smoothstep(1.0, 0.9, r)
    rgb = np.ones((size, size, 3), dtype=np.float32)
    return rgb, alpha


def debris(rng, size=64):
    """A clod of dirt. Alpha blended, tinted by the code."""
    s = (size, size)
    _, _, r, _ = coords(s)
    n = fbm(s, 4, rng)
    alpha = smoothstep(0.52, 0.62, (1.0 - r) * 0.85 + n * 0.3)
    shade = 0.55 + 0.45 * fbm(s, 9, rng, octaves=3)
    rgb = np.repeat(shade[..., None], 3, axis=-1)
    return rgb, alpha * smoothstep(1.0, 0.85, r)


def main():
    out = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else DEFAULT_OUT)
    os.makedirs(out, exist_ok=True)
    rng = np.random.default_rng(1876)         # fixed seed: same textures every run

    def write(name, tex):
        save(os.path.join(out, name + '.png'), *tex)

    for i in range(4):
        write('smoke_%d' % i, smoke(rng))
    write('flash_core', flash_core(rng))
    for i in range(3):
        write('flash_tongue_%d' % i, flash_tongue(rng))
    write('glow', glow())
    write('spark', spark())
    write('streak', streak())
    write('tracer', tracer())
    for i in range(4):
        write('fireball_%d' % i, fireball(rng))
    for i in range(4):
        write('flame_%d' % i, flame(rng))
    write('ring', ring(rng))
    for i in range(2):
        write('debris_%d' % i, debris(rng))
    print('wrote', len(os.listdir(out)), 'files to', out)


if __name__ == '__main__':
    main()
