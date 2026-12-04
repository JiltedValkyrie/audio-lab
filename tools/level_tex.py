#!/usr/bin/env python3
"""Pack the level tiles for the PVR: TILES.BIN, the disc file game_render.c loads. Host only, plain python, no numpy.

    python tools/level_tex.py <dir with tile_wall.pgm tile_floor.pgm tile_tile.pgm height_wall.pgm> <out TILES.BIN> [out HEIGHT.BIN]

Three tiles in LV_TEX order (wall, floor, tile), each a 64 x 64 grey RGB565 twiddled texture, NO mip levels (owner, 2026-12-03:
the single-pass trilinear mips banded on b7; the level draws them bilinear): 64 x 64 x 2 = 8,192 bytes a tile, 24,576 bytes the file
(build output, never committed). Twiddle: texel (x, y) is texel number spread(y) | spread(x) << 1, spread() puts bit k of its argument
at bit 2k (KOS TWIDOUT). Grey 8 bit packed r5 g6 b5 with rounding.
"""
import sys

N = 64
TILE = N * N * 2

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
    if len(sys.argv) == 4:      # HEIGHT.BIN: height_wall.pgm's 64 x 64 bytes, row 0 = v 0, the bottom of the panel, same rows as the picture, for the normal map (src/demo/walk/game_nmap.c)
        rows = read_pgm("%s/height_wall.pgm" % src)
        with open(sys.argv[3], "wb") as f:
            f.write(bytes(v for row in rows for v in row))
        print("HEIGHT.BIN %d bytes" % (N * N))
    data = b"".join(tile(read_pgm("%s/tile_%s.pgm" % (src, name))) for name in ("wall", "floor", "tile"))
    assert len(data) == 3 * TILE
    with open(dst, "wb") as f:
        f.write(data)
    print("TILES.BIN %d bytes" % len(data))
