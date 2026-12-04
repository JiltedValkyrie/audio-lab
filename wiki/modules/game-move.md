---
title: Movement and collision (game_move)
tags: [module, walk-demo, sh4]
updated: 2026-12-04
sources: [src/demo/walk/game_move.c, src/demo/walk/game_move.h, src/demo/walk/level_data.h]
---
# Movement and collision (game_move)

**What you will learn:** how the player moves, collides with walls, finds the room and the floor tag, and casts rays, and what that costs.
**For:** anyone changing walk speed, collision, footstep timing, room lookup or the shot ray.

Pure maths on the baked level (level_data.h), no KOS: host-testable through SH4ZAM's portable C path. Axes as the mailbox: metres, x right, y forward, z up; yaw radians about +z, 0 = facing +y, counter-clockwise positive. Facing = (-sin yaw, cos yaw), right = (cos yaw, sin yaw).

## Rules

| Part | Rule | Status |
|---|---|---|
| Eye / ear | `eye` in the state: `GM_EYE` 1.7 m above the feet standing, `GM_EYE_LOW` 1.0 m crouched; the view, the shot, the echo rings, the mirror pass and the listener all read it | ESTIMATE (heights), FACT (code) |
| Crouch | held (pad: D-pad down): the eye moves at a steady rate between the two heights in `GM_CROUCH_S` 0.15 s (9 frames at 60 Hz), walk at `GM_CROUCH_V` 0.5 of `GM_SPEED` (1.5 m/s). Body height 1.8 m standing, 1.1 m crouched, not in code: collision is 2D walls, the lowest ceiling is 2.84 m (C07) and every opening is 4 m high, so nothing stops standing up | FACT (code; host check, a scratch tool not in the repo: eye 1.000 m at frame 9, 1.500 m walked in 1 s crouched, 3.000 m standing) |
| Body | circle `GM_RADIUS` 0.3 m | ESTIMATE |
| Walk | `GM_SPEED` 3.0 m/s; stick length capped at 1 | ESTIMATE |
| Turn | `GM_TURN` 2.1 rad/s (120 deg/s); look at half that; pitch clamped to -1..1; yaw wrapped at ±2π | FACT (code) |
| Footstep | every `GM_STEP_M` 0.75 m walked: `stepped` set, the caller clears it | FACT (code) |
| Collision | 2 substeps a frame; each pushes the circle out of every wall segment it overlaps; centre exactly on a wall: pushed along the wall's left normal | FACT (code) |
| Room | `gm_room_at`: plan rectangle test in `lv_room_order`, first hit, -1 outside. On a room change `visible` = rooms reachable through open edges within 2 hops (audio), a bit a room | FACT (code) |
| Floor tag | `gm_floor_tag`: `LV_TAG_WATER` inside a puddle of the room (outline star-shaped about its centre: fan of triangles), else the tag of the nearest floor face centre in the room | FACT (code) |
| Ray | `gm_ray` / `gm_ray_n`: 2D ray from (x, y) along a unit direction against the wall segments up to maxd m; parallel segments skipped; `gm_ray_n` also gives the wall's unit normal on the side the ray came from (the mirror for a ricochet) | FACT (code) |

## Cost

| Item | Value | Status |
|---|---|---|
| State | 40 B (sizeof gm_state_t; 36 B before the crouch's `eye`) | COMPUTED |
| Code | 2,144 B text (game_move.o; 2,008 B before the crouch, +136 B) | MEASURED (sh-elf-size, KOS build 2026-12-04) |
| Crouch in other objects | game_app.o +12 B, game_mirror.o +12 B (3,032 -> 3,044), game_echo.o -4 B, game_view.o and game_render.o text 0; baseline: the whole src tree of commit 9b22831 against that of 7658e75, each built alone with the same flags | MEASURED (sh-elf-size, 2026-12-04) |
| CPU | about 0.05 ms a frame (137 wall segments, circle test, 2 substeps) | ESTIMATE |
| RAM, VRAM, AICA otherwise | 0 | FACT |
| The style pass of game_move.c and game_move.h (header, docs, braces, one statement and one declaration a line, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: none (pure maths, SH4ZAM: `shz_sincosf`, `shz_sqrtf`, `shz_vec2_*`, `shz_saturatef`, `shz_clampf`, `shz_fabsf`).

## Related

- [Pistol and shot](game-gun.md)
- [Puddles](game-puddles.md)
