#!/usr/bin/env python3
"""Pack the yard's night sky for the PVR: SKY.BIN, the disc file game_render.c loads. Host only, plain python, no numpy.

    python tools/sky_pack.py <out SKY.BIN>

Takes the geometry and the window tile straight from tools/level_sky.py (mesh(), window_tile(), C_TOP), the same numbers its text
files carry. Little endian, in this order:
  header   16 B: "SKY1", bg colour u32 0xFFRRGGBB (the top band, the frame's background), flat quads u16, textured quads u16,
           star triangles u16, 0 u16
  tile     64 x 64 RGB565 twiddled (as tools/level_tex.py), row 0 = v 0: 8,192 B
  flat     per quad 4 vertices, each x y z f32 + colour u32 0xFFRRGGBB: 64 B a quad, strip order
  tex      per quad 4 vertices, each x y z u v f32: 80 B a quad, strip order
  tri      per star 3 vertices, each x y z f32 + colour u32: 48 B a star
Build output, never committed.
"""
import struct
import sys

import level_sky
from level_tex import spread

MAGIC = b"SKY1"

def rgb565(r, g, b):
    return (((r * 31 + 127) // 255) << 11) | (((g * 63 + 127) // 255) << 5) | ((b * 31 + 127) // 255)

def argb(r, g, b):
    return 0xFF000000 | (r << 16) | (g << 8) | b

def tile(img):
    """64 x 64 rows of (r, g, b) into twiddled RGB565 bytes."""
    n = level_sky.N
    out = bytearray(n * n * 2)
    for y in range(n):
        for x in range(n):
            i = 2 * (spread(y) | (spread(x) << 1))
            struct.pack_into("<H", out, i, rgb565(*img[y][x]))
    return bytes(out)

def pack():
    """SKY.BIN bytes and its counts (flat quads, textured quads, stars)."""
    flat, tex, tri = level_sky.mesh()
    body = [struct.pack("<4sIHHHH", MAGIC, argb(*level_sky.C_TOP), len(flat), len(tex), len(tri), 0),
            tile(level_sky.window_tile())]
    for q in flat:
        body += [struct.pack("<3fI", x, y, z, argb(r, g, b)) for x, y, z, r, g, b in q]
    for q in tex:
        body += [struct.pack("<5f", *v) for v in q]
    for p, rgb in tri:
        body += [struct.pack("<3fI", x, y, z, argb(*rgb)) for x, y, z in p]
    return b"".join(body), (len(flat), len(tex), len(tri))

if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    data, (nf, nt, ns) = pack()
    with open(sys.argv[1], "wb") as f:
        f.write(data)
    print("SKY.BIN flat quads %d, textured quads %d, stars %d, %d bytes" % (nf, nt, ns, len(data)))
