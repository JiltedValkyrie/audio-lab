#!/usr/bin/env python3
"""Pack the level tiles for the PVR: TILES.BIN, the disc file game_render.c loads. Host only, plain python, no numpy.

    python tools/level_tex.py <dir with tile_wall.pgm tile_floor.pgm tile_tile.pgm height_wall.pgm> <out TILES.BIN> [out HEIGHT.BIN]

Three tiles in LV_TEX order (wall, floor, tile), each a 64 x 64 grey RGB565 twiddled texture with its whole mip chain
down to 1 x 1: 0x2AB0 = 10,928 bytes a tile, 32,784 bytes the file (build output, never committed).
Chain layout is KOS's (utils/pvrtex, pvr_texture.c): the first 6 bytes are padding, then 1 x 1 at 0x06, 2 x 2 at 0x08, 4 x 4 at 0x10,
8 x 8 at 0x30, 16 x 16 at 0x0B0, 32 x 32 at 0x2B0, 64 x 64 at 0xAB0. Twiddle: texel (x, y) is texel number
spread(y) | spread(x) << 1, spread() puts bit k of its argument at bit 2k (KOS TWIDOUT). Each mip is the 2 x 2 average of the one above,
taken in 8 bit grey, then packed r5 g6 b5 with rounding.
"""
import sys

N = 64
OFFSET = {1: 0x06, 2: 0x08, 4: 0x10, 8: 0x30, 16: 0xB0, 32: 0x2B0, 64: 0xAB0}
CHAIN = 0x2AB0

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

def halve(img, n):
    h = n // 2
    return [[(img[2 * y][2 * x] + img[2 * y][2 * x + 1] + img[2 * y + 1][2 * x] + img[2 * y + 1][2 * x + 1] + 2) // 4 for x in range(h)] for y in range(h)]

def chain(img):
    out = bytearray(CHAIN)
    n = N
    while True:
        base = OFFSET[n]
        for y in range(n):
            for x in range(n):
                i = base + 2 * (spread(y) | (spread(x) << 1))
                p = rgb565(img[y][x])
                out[i] = p & 255; out[i + 1] = p >> 8
        if n == 1:
            return bytes(out)
        img = halve(img, n); n //= 2

if __name__ == "__main__":
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    src, dst = sys.argv[1], sys.argv[2]
    if len(sys.argv) == 4:      # HEIGHT.BIN: height_wall.pgm's 64 x 64 bytes, row 0 = v 0, the bottom of the panel, same rows as the picture, for the normal map (src/demo/walk/game_nmap.c)
        rows = read_pgm("%s/height_wall.pgm" % src)
        with open(sys.argv[3], "wb") as f:
            f.write(bytes(v for row in rows for v in row))
        print("HEIGHT.BIN %d bytes" % (N * N))
    data = b"".join(chain(read_pgm("%s/tile_%s.pgm" % (src, name))) for name in ("wall", "floor", "tile"))
    assert len(data) == 3 * CHAIN
    with open(dst, "wb") as f:
        f.write(data)
    print("TILES.BIN %d bytes" % len(data))
