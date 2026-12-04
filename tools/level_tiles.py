#!/usr/bin/env python3
"""Detail tiles of the level look: nine grey 64 x 64 colour tiles and six height tiles, made here, no asset in git. Host only, plain python, no numpy.

    python tools/level_tiles.py <out dir> [loud]

"loud" (or RELIEF_LOUD = True) writes the four detail height tiles with their stronger depths; everything else is the same bytes.

Writes binary PGM (P5, 8 bit, 64 x 64 = 4,096 bytes of pixels each), build output, never committed:
  tile_wall.pgm    cast concrete panel, 2 m a repeat: soft mottle, one joint along the tile's edges, four tie holes
  tile_floor.pgm   floor slab, 2 m a repeat: mottle, sawn joints along the edges
  tile_tile.pgm    room E: 0.3 m tiles, 2 x 2 a repeat of 0.6 m, grout lines
  height_wall.pgm  the wall panel's HEIGHT (255 = the face, lower = deeper): the chamfered joint and the dished tie holes, no mottle. Feeds
                   sh4der_normalmap_from_height for the muzzle flash relief (a later step); the static look does not need it.
  tile_wall_base.pgm, tile_wall_streak.pgm, tile_wall_repair.pgm, tile_wall_repair_b.pgm   variants of the wall tile, one a 2 m panel: the floor
                   row's wear band, run marks on an upper panel, a plaster repair on a floor panel (two shapes). panel_tile() says which panel
                   takes which.
  tile_floor_lane.pgm   the floor tile with a worn lane on its u edge, for corridor floors (u across the corridor).
  height_wall_base.pgm, height_wall_repair.pgm, height_wall_repair_b.pgm, height_floor_lane.pgm   the HEIGHT of those four tiles, same rows and
                   repeat as their colour tile. The H_ constants are the depth of each mark.
  height_tile.pgm  the HEIGHT of room E's small tiles: a sloped groove on each grout line, 0.6 m a repeat like tile_tile.
Grey only: a tile multiplies the baked vertex colour (PVR modulate), so the tones and the light stay the bake's. The wall tile's
joint has its lower lip a little lighter: light from above, baked, no bump pass. Mean of a tile is about 0.95 (measured 0.948 to 0.952): the bake's gain
takes it back (1.4 -> 1.49).
Row 0 is v = 0 (the bottom of a wall panel), column 0 is u = 0. UV rule (tools/level_bake.py): world-metre box projection, the
face's dominant normal axis picks the plane, uv = metres / repeat.
The same bytes every run: the noise is a fixed integer hash, no random module, no clock.
"""
import math
import os
import sys

N = 64
REPEAT_M = {"tile_wall": 2.0, "tile_floor": 2.0, "tile_tile": 0.6, "height_wall": 2.0,
            "tile_wall_base": 2.0, "tile_wall_streak": 2.0, "tile_wall_repair": 2.0, "tile_floor_lane": 2.0, "tile_wall_repair_b": 2.0,
            "height_wall_base": 2.0, "height_wall_repair": 2.0, "height_wall_repair_b": 2.0, "height_floor_lane": 2.0,
            "height_tile": 0.6}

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

BAND_ROWS, BAND_DEPTH = 12, 0.07                    # base wear band: 36 cm up from the floor, soft over its top 12 cm
STREAKS = ((11, 1.6, 0.110), (29, 2.4, 0.077), (50, 1.3, 0.100))      # column, half width (texels), depth at the top
STREAK_FOOT = 20                                    # a streak dies at this row (0.6 m up the panel)
PATCH = (22, 44, 42, 58)                            # plaster repair: x0, y0, x1, y1 (0.6 x 0.42 m, 1.3 to 1.7 m up)
PATCH_B = (30, 33, 44, 50)                          # the second repair: narrower, taller, lower (0.42 x 0.51 m, 1.0 to 1.5 m up)
PATCH_LIFT, PATCH_EDGE, PATCH_NOTCH = 0.05, 0.08, 4
LANE_HALF, LANE_DEPTH = 9, 0.06                     # floor lane: 0.5 m wide, centred on the tile's u edge

def tile_wall_base():
    """The wall panel that stands on the floor: the wall tile with a darker wear band along its bottom."""
    t = tile_wall()
    for y in range(BAND_ROWS):
        k = min(1.0, (BAND_ROWS - y) / 4.0)
        for x in range(N):
            t[y][x] *= 1.0 - BAND_DEPTH * k * (0.8 + 0.2 * _hash(x, 0, 51))
    return t

def tile_wall_streak():
    """An upper wall panel with three faint run marks from its top edge."""
    t = tile_wall()
    for y in range(STREAK_FOOT, N):
        fall = ((y - STREAK_FOOT) / float(N - 1 - STREAK_FOOT)) ** 0.7
        for x in range(N):
            s = sum(depth * math.exp(-((x - cx) / half) ** 2) for cx, half, depth in STREAKS)
            t[y][x] *= 1.0 - s * fall
    return t

def _repair(patch, side):
    """The floor panel with a plaster repair: a lighter patch, a darker lip on its lower side and on one other side, the top corner away from that
    side notched. side: -1 the lip is on the left, +1 on the right."""
    t = tile_wall_base()
    x0, y0, x1, y1 = patch
    def inside(x, y):
        if not (x0 <= x < x1 and y0 <= y < y1):
            return False
        far = (x >= x1 - PATCH_NOTCH) if side < 0 else (x < x0 + PATCH_NOTCH)
        return not (far and y >= y1 - PATCH_NOTCH)
    for y in range(y0, y1):
        for x in range(x0, x1):
            if not inside(x, y):
                continue
            edge = not (inside(x + side, y) and inside(x, y - 1))     # the other two sides sit flush
            t[y][x] = min(1.0, t[y][x] * ((1.0 - PATCH_EDGE) if edge else (1.0 + PATCH_LIFT)))
    return t

def tile_wall_repair():
    return _repair(PATCH, -1)

def tile_wall_repair_b():
    return _repair(PATCH_B, 1)

def tile_floor_lane():
    """The corridor floor slab with a worn lane along its u edge (half on each side of the wrap)."""
    t = tile_floor()
    for y in range(N):
        for x in range(N):
            d = min(x, N - x)
            t[y][x] *= 1.0 - LANE_DEPTH * max(0.0, min(1.0, (LANE_HALF - d) / 4.0))
    return t

# Relief of the detail tiles (255 = the plain face, lower = deeper), one height tile for each colour tile that has relief of its own. The depths are
# shares of the full joint depth: raise one to make that mark stand out more in the flash.
RELIEF_LOUD = True                                  # True (or a third argument "loud"): the four depths below take their second, stronger values
H_WEAR_DEPTH = 0.21                                 # the base band: how far the worn foot of the wall sits back (loud: 0.30)
H_WEAR_PIT = 0.14                                   # the band's pits, on top of the wear (loud: 0.20)
H_WEAR_FADE = 8                                     # rows over which the worn foot rises back to the face: no line along its top
H_PATCH_PROUD = 0.10                                # a repair stands this far out of the wall: the face around it is written this much lower (loud: 0.25)
H_PATCH_BEVEL = 3                                   # texels of slope round a repair: a rounded plaster edge
H_RIM, H_RIM_FALL = 4, 6                            # a repair panel keeps the wall's own height this many texels in from every edge, then sinks over this many
H_LANE_DEPTH = 0.08                                 # the floor lane's hollow at its middle: worn, not a groove (loud: 0.30)
H_FLOOR_CHAMFER = 3                                 # texels of slope either side of a sawn floor joint
H_GROUT_CHAMFER = 2                                 # texels of slope either side of a grout line (2 cm at the 0.6 m repeat)
LOUD = {"H_WEAR_DEPTH": 0.30, "H_WEAR_PIT": 0.20, "H_PATCH_PROUD": 0.25, "H_LANE_DEPTH": 0.30}

def set_relief(loud):
    """Pick the relief depths: the default set, or the stronger one. Call before the height tiles are made."""
    if loud:
        globals().update(LOUD)

def _smooth(k):
    k = max(0.0, min(1.0, k))
    return k * k * (3.0 - 2.0 * k)

def height_wall_base():
    """Height of the floor-row wall panel: the wall's joint and tie holes, and a worn, pitted foot under the wear band's line."""
    t = height_wall()
    lo, hi = _noise(8, 61), _noise(16, 62)                    # the pits: two sizes of soft noise, no blocks, no row of equal marks
    for y in range(BAND_ROWS):
        k = _smooth((BAND_ROWS - y) / float(H_WEAR_FADE))
        for x in range(N):
            pit = 0.5 + 0.3 * lo[y][x] + 0.2 * hi[y][x]
            t[y][x] = min(t[y][x], 1.0 - k * (H_WEAR_DEPTH + H_WEAR_PIT * pit))
    return t

def _height_repair(patch, side):
    """Height of a repair panel: the base panel, its face written lower by H_PATCH_PROUD inside the joint's rim, and the patch back at full height
    with a sloped edge. The H_RIM texels along every edge are the base panel's own, so a repair panel meets any other wall panel without a step."""
    x0, y0, x1, y1 = patch
    def inside(x, y):
        if not (x0 <= x < x1 and y0 <= y < y1):
            return False
        far = (x >= x1 - PATCH_NOTCH) if side < 0 else (x < x0 + PATCH_NOTCH)
        return not (far and y >= y1 - PATCH_NOTCH)
    t = height_wall_base()
    for y in range(N):
        for x in range(N):
            ring = min(x, N - x, y, N - y)
            t[y][x] *= 1.0 - H_PATCH_PROUD * _smooth((ring - H_RIM) / float(H_RIM_FALL))
    for y in range(y0, y1):
        for x in range(x0, x1):
            if not inside(x, y):
                continue
            rim = min(d for d in range(1, H_PATCH_BEVEL + 2)
                      if d > H_PATCH_BEVEL or not (inside(x - d, y) and inside(x + d, y) and inside(x, y - d) and inside(x, y + d)))
            t[y][x] = (1.0 - H_PATCH_PROUD) + H_PATCH_PROUD * _smooth(rim / float(H_PATCH_BEVEL + 1))
    return t

def height_wall_repair():
    return _height_repair(PATCH, -1)

def height_wall_repair_b():
    return _height_repair(PATCH_B, 1)

def height_floor_lane():
    """Height of the corridor floor slab: sawn joints on the tile's edges and the lane as a shallow hollow along the u edge."""
    ch = [_smooth(min(i, N - i) / float(H_FLOOR_CHAMFER)) for i in range(N)]
    t = [[min(ch[x], ch[y]) for x in range(N)] for y in range(N)]
    for y in range(N):
        for x in range(N):
            d = min(x, N - x)
            t[y][x] = min(t[y][x], 1.0 - H_LANE_DEPTH * _smooth((LANE_HALF - d) / float(LANE_HALF)))
    return t

def height_tile():
    """Height of room E's small tiles: full depth on the grout lines of tile_tile (rows and columns 0 and 32), a smooth slope either side."""
    ch = [_smooth(min(i % 32, 32 - i % 32) / float(H_GROUT_CHAMFER)) for i in range(N)]
    return [[min(ch[x], ch[y]) for x in range(N)] for y in range(N)]

def panel_tile(axis, plane, cu, cv):
    """Which wall tile a 2 m wall panel takes. axis: 0 the wall faces x, 1 it faces y; plane: the wall's coordinate on that axis, rounded to a whole
    metre; cu, cv: floor(u), floor(v) of the panel in tile repeats (v = 0 is the floor row). Returns "wall_base", "wall_repair", "wall_repair_b",
    "wall_streak" or "wall". The floor row carries the wear band, one floor panel in eight a repair (either of the two), one upper panel in three
    the streaks."""
    h = int(_hash(cu * 31 + plane * 7 + axis, cv, 52) * 65535.0)
    if cv == 0:
        if h % 8 != 1:
            return "wall_base"
        return "wall_repair" if (h // 8) % 2 == 0 else "wall_repair_b"
    return "wall_streak" if h % 3 == 0 else "wall"

def write_pgm(path, t):
    px = bytes(max(0, min(255, int(round(v * 255)))) for row in t for v in row)
    with open(path, "wb") as f:
        f.write(b"P5\n%d %d\n255\n" % (N, N)); f.write(px)
    return sum(px) / len(px) / 255.0

def main(a):
    if len(a) not in (2, 3) or (len(a) == 3 and a[2] != "loud"):
        raise SystemExit("usage: level_tiles.py <out dir> [loud]")
    set_relief(RELIEF_LOUD or len(a) == 3)
    os.makedirs(a[1], exist_ok=True)
    for name, fn in (("tile_wall", tile_wall), ("tile_floor", tile_floor), ("tile_tile", tile_tile), ("height_wall", height_wall),
                     ("tile_wall_base", tile_wall_base), ("tile_wall_streak", tile_wall_streak), ("tile_wall_repair", tile_wall_repair),
                     ("tile_floor_lane", tile_floor_lane), ("tile_wall_repair_b", tile_wall_repair_b),
                     ("height_wall_base", height_wall_base), ("height_wall_repair", height_wall_repair), ("height_wall_repair_b", height_wall_repair_b),
                     ("height_floor_lane", height_floor_lane), ("height_tile", height_tile)):
        mean = write_pgm(os.path.join(a[1], name + ".pgm"), fn())
        print("%s.pgm  %d x %d  repeat %.1f m  mean %.3f" % (name, N, N, REPEAT_M[name], mean))

if __name__ == "__main__":
    main(sys.argv)
