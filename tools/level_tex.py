#!/usr/bin/env python3
"""Pack the level tiles for the PVR: TILES.BIN and HEIGHT.BIN, the disc files game_render.c loads. Host only, plain python, no numpy.

    python tools/level_tex.py <dir with the tile_*.pgm and height_*.pgm of tools/level_tiles.py> <out TILES.BIN> [out HEIGHT.BIN]

TILES.BIN: the tiles of TILES in that order (tile id = index + 1, LV_TEX_* in src/demo/walk/level_data.h; tools/level_bake.py checks the
enum against this list), each a 64 x 64 grey RGB565 twiddled texture, NO mip levels (single-pass trilinear over a mip chain bands on the PVR;
the level draws them bilinear): 64 x 64 x 2 = 8,192 bytes a tile. Twiddle: texel (x, y) is texel number spread(y) | spread(x) << 1,
spread() puts bit k of its argument at bit 2k (KOS TWIDOUT). Grey 8 bit packed r5 g6 b5 with rounding.
HEIGHT.BIN: the heights of HEIGHTS in that order, 64 x 64 bytes each, row 0 = v 0 (the bottom of the panel, the same rows as the picture), for
the normal map (src/demo/walk/game_nmap.c). Which tile takes which height: TILE_HEIGHT. Both files are build output, never committed.
"""
import sys

N = 64
TILE = N * N * 2

TILES = ["wall", "floor", "tile", "wall_base", "wall_streak", "wall_repair", "wall_repair_b", "floor_lane"]
HEIGHTS = ["wall", "wall_base", "wall_repair", "wall_repair_b", "floor_lane", "tile"]
TILE_HEIGHT = {"wall": "wall", "wall_streak": "wall", "wall_base": "wall_base", "wall_repair": "wall_repair",
               "wall_repair_b": "wall_repair_b", "floor_lane": "floor_lane", "tile": "tile"}     # a tile not named here has no relief

def tile_id(name):
    """The texture id of a tile name (LV_TEX_*): its place in TILES plus one; 0 is untextured."""
    return TILES.index(name) + 1

def read_pgm(path):
    with open(path, "rb") as f:
        d = f.read()
    parts = d.split(None, 4)                 # P5 w h maxval, then one whitespace byte and the pixels
    assert parts[0] == b"P5" and int(parts[1]) == N and int(parts[2]) == N and int(parts[3]) == 255, path
    px = d[len(d) - N * N:]
    return [list(px[y * N:(y + 1) * N]) for y in range(N)]

def spread(v):
    r = 0
    for k in range(6):
        r |= ((v >> k) & 1) << (2 * k)
    return r

def rgb565(g):
    return (((g * 31 + 127) // 255) << 11) | (((g * 63 + 127) // 255) << 5) | ((g * 31 + 127) // 255)

def tile(img):
    out = bytearray(TILE)
    for y in range(N):
        for x in range(N):
            i = 2 * (spread(y) | (spread(x) << 1))
            p = rgb565(img[y][x])
            out[i] = p & 255; out[i + 1] = p >> 8
    return bytes(out)

if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    src, dst = sys.argv[1], sys.argv[2]
    if len(sys.argv) == 4:
        data = b"".join(bytes(v for row in read_pgm("%s/height_%s.pgm" % (src, name)) for v in row) for name in HEIGHTS)
        with open(sys.argv[3], "wb") as f:
            f.write(data)
        print("HEIGHT.BIN %d heights, %d bytes" % (len(HEIGHTS), len(data)))
    data = b"".join(tile(read_pgm("%s/tile_%s.pgm" % (src, name))) for name in TILES)
    with open(dst, "wb") as f:
        f.write(data)
    print("TILES.BIN %d tiles, %d bytes" % (len(TILES), len(data)))
