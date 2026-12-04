#!/usr/bin/env python3
"""Detail tiles of the level look (step 2): four grey 64 x 64 tiles, made here, no asset in git. Host only, plain python, no numpy.

    python tools/level_tiles.py <out dir>

Writes binary PGM (P5, 8 bit, 64 x 64 = 4,096 bytes of pixels each), build output, never committed:
  tile_wall.pgm    cast concrete panel, 2 m a repeat: soft mottle, one joint along the tile's edges, four tie holes
  tile_floor.pgm   floor slab, 2 m a repeat: mottle, sawn joints along the edges
  tile_tile.pgm    room E: 0.3 m tiles, 2 x 2 a repeat of 0.6 m, grout lines
  height_wall.pgm  the wall panel's HEIGHT (255 = the face, lower = deeper): the chamfered joint and the dished tie holes, no mottle. Feeds
                   sh4der_normalmap_from_height for the muzzle flash relief (a later step); the static look does not need it.
Grey only: a tile multiplies the baked vertex colour (PVR modulate), so the tones and the light stay the bake's. The wall tile's
joint has its lower lip a little lighter: light from above, baked, no bump pass. Mean of a tile is about 0.95 (measured 0.948 to 0.952): the bake's gain
takes it back (1.4 -> 1.49).
Row 0 is v = 0 (the bottom of a wall panel), column 0 is u = 0. UV rule (tools/level_bake.py): world-metre box projection, the
face's dominant normal axis picks the plane, uv = metres / repeat.
The same bytes every run: the noise is a fixed integer hash, no random module, no clock.
"""
import os
import sys

N = 64
REPEAT_M = {"tile_wall": 2.0, "tile_floor": 2.0, "tile_tile": 0.6, "height_wall": 2.0}

def _hash(x, y, seed):
    h = (x * 374761393 + y * 668265263 + seed * 2246822519) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0

def _noise(cells, seed):
    """Tileable value noise, N x N, -1..1: a cells x cells lattice of hashed values, bilinear between them."""
    out = [[0.0] * N for _ in range(N)]
    for y in range(N):
        fy = y * cells / N; iy = int(fy); ty = fy - iy
        for x in range(N):
            fx = x * cells / N; ix = int(fx); tx = fx - ix
            a = _hash(ix % cells, iy % cells, seed); b = _hash((ix + 1) % cells, iy % cells, seed)
            c = _hash(ix % cells, (iy + 1) % cells, seed); d = _hash((ix + 1) % cells, (iy + 1) % cells, seed)
            out[y][x] = ((a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty) * 2 - 1
    return out

TIE = [(16, 16), (48, 16), (16, 48), (48, 48)]      # tie holes, a quarter in from each edge

def tile_wall():
    lo, hi = _noise(4, 11), _noise(16, 12)
    t = [[0.95 + 0.030 * lo[y][x] + 0.012 * hi[y][x] for x in range(N)] for y in range(N)]
    for i in range(N):
        t[N - 1][i] = min(t[N - 1][i] + 0.05, 1.0)   # the lip under the joint (the top row of the panel below) catches the light
    for i in range(N):
        t[0][i] = 0.77; t[i][0] = 0.77               # the joint (thin, quiet up close)
    for x, y in TIE:
        t[y][x] = 0.85                               # one texel (3 cm): bilinear makes it a soft dot (no mip levels)
    return t

def tile_floor():
    lo, hi = _noise(3, 21), _noise(16, 22)
    t = [[0.95 + 0.035 * lo[y][x] + 0.015 * hi[y][x] for x in range(N)] for y in range(N)]
    for i in range(N):
        t[0][i] = 0.74; t[i][0] = 0.74
    return t

def tile_tile():
    t = [[0.97 + 0.04 * (_hash(x // 32, y // 32, 31) - 0.5) for x in range(N)] for y in range(N)]
    for i in range(N):
        for k in (0, 32): t[k][i] = 0.76; t[i][k] = 0.76
    return t

def height_wall():
    def smooth(k):
        k = max(0.0, min(1.0, k))
        return k * k * (3.0 - 2.0 * k)
    ch = [smooth(min(i, N - i) / 4.0) for i in range(N)]      # the joint: full depth on the edge, a smooth chamfer 4 texels (12 cm) either side
    t = [[min(ch[x], ch[y]) for x in range(N)] for y in range(N)]
    for cx, cy in TIE:                                        # a tie hole: a dish 3 texels in radius
        for y in range(cy - 3, cy + 4):
            for x in range(cx - 3, cx + 4):
                r = ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5
                t[y][x] = min(t[y][x], 0.35 + 0.65 * smooth(r / 3.0))
    return t

def write_pgm(path, t):
    px = bytes(max(0, min(255, int(round(v * 255)))) for row in t for v in row)
    with open(path, "wb") as f:
        f.write(b"P5\n%d %d\n255\n" % (N, N)); f.write(px)
    return sum(px) / len(px) / 255.0

def main(a):
    if len(a) != 2:
        raise SystemExit("usage: level_tiles.py <out dir>")
    os.makedirs(a[1], exist_ok=True)
    for name, fn in (("tile_wall", tile_wall), ("tile_floor", tile_floor), ("tile_tile", tile_tile), ("height_wall", height_wall)):
        mean = write_pgm(os.path.join(a[1], name + ".pgm"), fn())
        print("%s.pgm  %d x %d  repeat %.1f m  mean %.3f" % (name, N, N, REPEAT_M[name], mean))

main(sys.argv)
