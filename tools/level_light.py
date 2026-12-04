#!/usr/bin/env python3
"""Per-vertex light for the baked level (step 1 of the level look). Host only, numpy only. Called by tools/level_bake.py when tools/level_lights.cfg exists.

Per vertex: colour = clamp(base x gain x (ambient x AO^strength + sum over lamps of lamp colour x Lambert x falloff x shadow)).
  AO      N rays over the vertex's hemisphere against every triangle of the level, either side. Directions: cosine-weighted by Malley's method (a uniform point on
          the unit disc lifted to the hemisphere) from a Hammersley point set, the textbook construction (Pharr, Jakob, Humphreys, "Physically Based Rendering",
          sections on low-discrepancy sequences and sampling a hemisphere with a cosine distribution). A ray that meets a surface closer than the reach counts as blocked,
          with a smooth fade 1 - (t / reach)^2 so a far hit counts less; AO = 1 - (blocked / N). A ray starts 2 cm off the surface.
  Lambert max(0, n . l); falloff (1 - d / range)^2 for d < range; shadow = one ray from the vertex to the lamp against every triangle.
Config (tools/level_lights.cfg), one item a line, '#' comments:
  ambient R G B          light colour that reaches every vertex, scaled by AO (0..1 each)
  gain G                 overall multiplier on base colour x light (the export's tones are dark, 58..150 of 255)
  ao_rays N | ao_reach M | ao_strength S
  lamp X Y Z R G B RANGE [name]   point lamp, metres in the level's axes, colour 0..1 (can exceed 1), range in metres
The same level and cfg always give the same bytes (no randomness).
"""
import math
import numpy as np

def parse_cfg(path):
    c = dict(ambient=(0.25, 0.25, 0.27), gain=1.0, ao_rays=64, ao_reach=2.5, ao_strength=1.0, lamps=[])
    for line in open(path, encoding="utf-8"):
        line = line.split("#")[0].split()
        if not line:
            continue
        k, v = line[0], line[1:]
        if k == "ambient": c["ambient"] = tuple(float(x) for x in v[:3])
        elif k == "gain": c["gain"] = float(v[0])
        elif k == "ao_rays": c["ao_rays"] = int(v[0])
        elif k == "ao_reach": c["ao_reach"] = float(v[0])
        elif k == "ao_strength": c["ao_strength"] = float(v[0])
        elif k == "lamp": c["lamps"].append((tuple(float(x) for x in v[:3]), tuple(float(x) for x in v[3:6]), float(v[6]), v[7] if len(v) > 7 else "lamp"))
        else: raise SystemExit("level_lights.cfg: unknown key %r" % k)
    return c

def radical_inverse_2(i):
    """Van der Corput radical inverse, base 2: the 32 bits of i mirrored about the binary point."""
    i = ((i << 16) | (i >> 16)) & 0xFFFFFFFF
    i = (((i & 0x55555555) << 1) | ((i & 0xAAAAAAAA) >> 1))
    i = (((i & 0x33333333) << 2) | ((i & 0xCCCCCCCC) >> 2))
    i = (((i & 0x0F0F0F0F) << 4) | ((i & 0xF0F0F0F0) >> 4))
    i = (((i & 0x00FF00FF) << 8) | ((i & 0xFF00FF00) >> 8))
    return i * 2.3283064365386963e-10          # 2^-32

def hemisphere(n):
    """n cosine-weighted unit directions about +z: Hammersley points (i / n, radical inverse of i) mapped by Malley's method."""
    out = []
    for i in range(n):
        u1 = i / n; u2 = radical_inverse_2(i)
        r = math.sqrt(u1); phi = 2.0 * math.pi * u2
        x = r * math.cos(phi); y = r * math.sin(phi)
        out.append((x, y, math.sqrt(max(0.0, 1.0 - x * x - y * y))))
    return np.array(out)

def hit_t(o, D, v0, e1, e2, tmax):
    """Moller-Trumbore, two-sided: o (3,), D (R,3), triangles (T,3) -> (R,T) hit distance, inf where none or beyond tmax."""
    p = np.cross(D[:, None, :], e2[None, :, :])
    det = np.einsum("tj,rtj->rt", e1, p)
    ok = np.abs(det) > 1e-9
    inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
    s = o[None, :] - v0
    u = np.einsum("tj,rtj->rt", s, p) * inv
    q = np.cross(s, e1)
    v = np.einsum("rj,tj->rt", D, q) * inv
    t = np.einsum("tj,tj->t", e2, q)[None, :] * inv
    good = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 1e-4) & (t < tmax)
    return np.where(good, t, np.inf)

def bake(pos, nrm, base, tris, cfg):
    """pos (V,3), nrm (V,3) unit, base (V,3) 0..255, tris (T,3,3). Returns (V,3) uint8 and a stats dict."""
    pos = np.asarray(pos, float); nrm = np.asarray(nrm, float); base = np.asarray(base, float)
    v0 = tris[:, 0]; e1 = tris[:, 1] - tris[:, 0]; e2 = tris[:, 2] - tris[:, 0]
    cen = tris.mean(axis=1); rad = np.linalg.norm(tris - cen[:, None, :], axis=2).max(axis=1)
    H = hemisphere(cfg["ao_rays"]); reach = cfg["ao_reach"]
    amb = np.array(cfg["ambient"]); out = np.zeros((len(pos), 3)); aos = np.zeros(len(pos))
    for i in range(len(pos)):
        n = nrm[i]; o = pos[i] + n * 0.02
        a = np.array([1.0, 0, 0]) if abs(n[0]) < 0.9 else np.array([0, 1.0, 0])
        t1 = np.cross(n, a); t1 /= np.linalg.norm(t1); t2 = np.cross(n, t1)
        D = H[:, 0:1] * t1 + H[:, 1:2] * t2 + H[:, 2:3] * n
        near = np.linalg.norm(cen - o, axis=1) < reach + rad
        occ = 0.0
        if near.any():
            t = hit_t(o, D, v0[near], e1[near], e2[near], reach).min(axis=1)
            occ = np.where(np.isfinite(t), 1.0 - (t / reach) ** 2, 0.0).mean()
        ao = max(0.0, 1.0 - occ); aos[i] = ao
        light = amb * (ao ** cfg["ao_strength"])
        for lp, lc, rng, _ in cfg["lamps"]:
            d = np.array(lp) - o; dist = float(np.linalg.norm(d))
            if dist >= rng or dist < 1e-6:
                continue
            l = d / dist; ndl = float(n @ l)
            if ndl <= 0:
                continue
            nr = np.linalg.norm(cen - o, axis=1) < dist + rad
            tt = hit_t(o, l[None, :], v0[nr], e1[nr], e2[nr], dist - 0.02) if nr.any() else np.array([[np.inf]])
            if np.isfinite(tt).any():
                continue
            light = light + np.array(lc) * ndl * (1 - dist / rng) ** 2 * (0.5 + 0.5 * ao)
        out[i] = np.clip(base[i] * cfg["gain"] * light, 0, 255)
    return np.rint(out).astype(np.uint8), dict(ao_min=float(aos.min()), ao_mean=float(aos.mean()), lit=int((out.max(axis=1) > 0).sum()))
