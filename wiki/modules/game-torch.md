---
title: Hand torch (game_torch)
tags: [module, walk-demo, sh4, pvr, graphics, lighting]
updated: 2026-12-04
sources: [src/demo/walk/game_torch.c/.h; src/demo/walk/game_view.c; src/demo/walk/game_render.c; src/demo/walk/game_app.c; third_party/sh4der-pvr sh4der_torch.h/.c; Makefile GAME_TORCH; host sweep]
---
# Hand torch (game_torch)

**What you will learn:** what the torch does, how its three parts are built and drawn, its numbers and where they come from, what it costs, and how to build without it.
**For:** anyone changing the torch's look, its controls or its cost.

The player carries a torch. D-pad up switches it on and off; it starts off at boot. There is no battery. The beam comes from the eye, so its cone is a circle round the screen centre.

## The three parts

All three come from SH4DER-PVR's `sh4der_torch.h` (the pinned copy in `third_party/sh4der-pvr`).

| Part | Where | What it does |
|---|---|---|
| Near add | game_view, per level vertex, while the light's `torch` is over 0 | adds amber to the baked vertex colour: `255 x sh4der_torch_near_at(d^2, 1, near, 1 / reach^2)`, so `near x (1 - d^2 / reach^2)` of full colour, clamped to 255 a channel |
| Carve | game_render, translucent list | darkens the screen outside the beam's circle (blend ZERO, DESTCOLOR), feathered from the edge out to the screen corner (`sh4der_torch_umax`) |
| Boost | game_render, translucent list, after the carve | lights the core (blend DESTCOLOR, ONE), amber tint, hot core radius `hot_u` |

The carve's strength follows how dark the place is: `power x sh4der_torch_dark(lum)`, where `lum` is the baked luminance of level vertices within 9.14 m of the eye and in front (Rec. 601 weights), low-passed at 3 per second. In a lit room the carve all but vanishes; in the dark it is full.

## Numbers

| Constant | Value | Meaning |
|---|---|---|
| `GT_CORE_COS2` | 0.941474 | cos^2 14 degrees: full strength inside |
| `GT_EDGE_COS2` | 0.859670 | cos^2 22 degrees: the beam's edge (the screen circle's radius, from the focal length 417 px) |
| `GT_REACH_M` | 18.29 m | near add reach (6 world units of 3.048 m) |
| `GT_STRENGTH` | 0.85 | near add at the eye, share of full colour |
| `GT_TINT_G`, `GT_TINT_B` | 0.94, 0.82 | amber: green and blue share |
| `GT_SAMPLE_M` | 9.14 m | luminance sample radius |
| `GT_SMOOTH` | 3.0 / s | luminance low-pass rate |
| power ramp | up 0.2 s, down 0.8 s | `sh4der_torch_power_step` |
| `hot_u` | about 0.29 | the library's hot core scaled from its 14 / 30 degree pair to 14 / 22 |
| boost | power, capped at 1.5 | |

The cone, reach, strength, tint and ramps are the numbers the dc-halo torch uses (its `flashlight.h` and `torch_draw`), so the two read alike.

## How it is drawn

- **Own headers:** the library's `sh4der_torch_headers` set depth compare ALWAYS, which would draw the beam over the pistol. game_render builds two headers with the same blends, depth compare GREATER and no depth write, and draws both meshes at z 6.9 (`GR_TORCH_Z`): over every level depth (at most 6.67, the 0.15 m near plane) and under the pistol (at least 7).
- **Order:** translucent list, after the puddles' reflection layer, before the echo rings and the shot effects. The carve first, then the boost.
- **Path:** `sh4der_torch_draw` (the library's store-queue submit).
- **Mesh:** both meshes in one buffer, `gt_mesh_t` (306 vertices of 16 B, carve first). `gt_build` writes nothing when the power is 0, and game_render skips the torch's draw when both counts are 0.

## Controls and prints

- D-pad up: toggle, on the press. D-pad down stays crouch ([game-move](game-move.md)).
- Click: each press (on and off) posts `AL_EV_ONESHOT` `WALK_SND_TORCH` at the player, 0.3 m under the eye (the hand; under 1 m, so no distance loss). The sound is the resident hit at 3 / 2 rate, set in walk_audio.c ([walk-audio](walk-audio.md)): sound RAM 0.
- Boot print, once, the first time the power reaches 1.0 (0.2 s after the first switch-on): `TORCH: <verts> verts (<bytes> B TA), frame <ms> ms avg, lum <0..1>`.

## Build switch

`make ... GAME_TORCH=0` builds without the torch: no game_torch.o, no sh4der_torch.o, no near add code in game_view, no `torch` field in `gv_light_t` and no luminance sample in `gv_frame_t`, no headers or draw in game_render. `GAME_TORCH ?= 1` is the default.

## Cost

| Item | Value | Status |
|---|---|---|
| Text, torch on | +3,380 B: game_torch.o 492, sh4der_torch.o 1,868, game_app.o +440 (wiring, print, click post), game_view.o +380 (near add, luminance sample), game_render.o +192 (headers, draw), game_gun.o +8 | MEASURED (sh-elf-size, each object against commit 7658e75 with the same flags, 2026-12-04) |
| bss, torch on | +4,976 B: the mesh buffer 4,904 B and the luminance sample 8 B (game_app.o, in the view frame), the two headers 64 B (game_render.o); the linked ELF shows +4,960 after alignment | MEASURED |
| Text and bss, torch off | +0 B in every object: the torch fields and code are behind GAME_TORCH; game_render.o and game_app.o differ from 7658e75 only by the stack slot of the sixth `gr_draw` argument | MEASURED (sh-elf-size, sh-elf-objdump) |
| State | `gt_state_t` 20 B on the main thread's stack | FACT (code) |
| TA, torch on | at most 9,856 B (306 vertices x 32 B, 2 headers) | MEASURED (host sweep) / COMPUTED |
| TA, torch off | 0 | FACT (code) |
| CPU, torch on | the near add and the luminance sample on every drawn level vertex (one squared distance, one compare, a multiply-add a channel); two meshes of at most 306 vertices built and sent | FACT (code) |
| VRAM, sound RAM | 0 | FACT |

With everything else drawn at its worst, the torch's 9,856 B brings the frame's worst TA (room R01) to 72,608 B: level 47,232, pistol and effects 4,224, puddle layer 10,624, echo rings 672, torch 9,856. With the normal-map cells at their cap (93,216 B, [the ledger](../hardware/ledger-vram.md)) that is 165,824 B, 31.6 % of the 524,288 B vertex buffer.

## Open

| Check | What to look for | Status |
|---|---|---|
| Look on hardware | carve edge soft, no band steps; beam under the pistol; amber reads warm, not yellow | OPEN until a boot |
| Frame time | the TORCH boot line's frame ms against the GAME line before the switch | OPEN until a boot |

## See also

- [First-person view build](game-view.md)
- [Level drawing on the PVR](game-render.md)
- [Walk demo game loop](game-app.md)
