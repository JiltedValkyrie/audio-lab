---
title: Echo rings overlay (game_echo)
tags: [module, walk-demo, sh4, pvr, graphics, audio, diagnostic]
updated: 2026-12-04
sources: [src/demo/walk/game_echo.c/.h; src/demo/walk/game_render.c/.h; src/demo/walk/game_app.c; host sweep and stills]
---
# Echo rings overlay (game_echo)

**What you will learn:** what the echo rings show, how they are worked out and drawn, what they cost, and when they appear.
**For:** anyone checking how the walk level's rooms should sound, or changing the overlay.

A diagnostic view. While the L trigger is held, the floor shows up to three thin rings round the last sound the game posted, with short ticks up the wall where a ring meets the room's box. Let go and nothing of it is built or drawn. It never shows in a clean view.

## What a ring means

It is a travel-time diagram, not the live wave front. A ring's radius is the path length of one first echo: the source mirrored in one wall of its room's plan box, to the listener where they stood at the post. So a ring marks how far the sound has gone when that echo reaches the listener. A live front at 343 m/s would cross a 2 m corridor in about 6 ms, under one frame, so it is not drawn.

- **Which echoes:** the four walls of the room's plan box (`lv_room[].plan`) give four first echoes; the three shortest distinct ones (paths within 5 cm, `GE_SAME_M`, make one ring) are drawn. A step at the middle of a corridor has both side walls at the same distance: one ring, not two on top of each other.
- **Sources:** each footstep (at the player) and each shot (at the muzzle), in the player's room. Impacts and thunder are not sources.
- **Strength:** 100, 65, 35 % for the shortest to the longest, all fading to nothing over 4 s (`GE_FADE_MS`).
- **Plan box only:** doorways count as wall, floors and ceilings give no ring, and a room that is not a box is treated as its box.

## How it is drawn

- **Ring:** 16 segments (`GE_SEGS`) round the source, 1 cm over the room's floor (`GE_LIFT_M`), each cut to the plan box, then at the near plane. Pieces that still join make one strip; a line is 1 px wide, offset half a pixel each side across its direction on screen.
- **Tick:** a 0.6 m (`GE_TICK_M`) upright line at each point where a ring leaves or enters the box, at most 6 a ring (`GE_TICKS`).
- **Colours (additive):** ring (80, 130, 150), tick (140, 175, 190), times strength and fade in the alpha.
- **PVR:** translucent list, after the puddles' layer and before the shot effects, with the effects' additive header (source alpha, destination one, depth compare, no depth write). Vertices by store queue (`pvr_dr_target`, `pvr_dr_commit`), the same path as the level. Steady lines, no flash.

## Cost

| Item | Value | Status |
|---|---|---|
| ELF text | +2,824 B (414,964 -> 417,788): `ge_draw` with the ring and tick code, `flush`, `ge_source`, the camera and near-plane steps, the store-queue `put` as a called function, the wiring | MEASURED (sh-elf-size, sh-elf-nm, KOS build 2026-12-04) |
| bss | +0 B (the scene's vertex count, 4 B, fits in alignment); the source state is 48 B on the main thread's stack | MEASURED |
| TA while held | mean 1,058 B, most 2,912 B (90 vertices) over 103,680 views (every room, eye every 0.5 m, 16 yaws, 3 pitches, a step at the eye); cap from the code 6,560 B (3 rings of at most 44 vertices: 16 segments and up to 6 piece starts, 2 vertices a point; 18 ticks of 4; header). Most ticks in one view 10 of the 18 allowed: the cap never cut a tick in the sweep; ticks past the sixth in a ring are dropped silently, which is fine for a diagnostic | MEASURED (host sweep) / COMPUTED |
| TA not held | 0 | FACT (code) |
| CPU while held | at most 48 segments cut and projected and 18 ticks a frame | FACT (code) |
| CPU not drawn | about 0.1 us per sound post (four square roots and a sort of four values); 0 per frame | ESTIMATE |
| VRAM, sound RAM | 0 | FACT |

The boot prints `ECHO: <verts> verts (<bytes> B TA)` in the 2 s block while the trigger is held.

## Open

| Check | What to look for | Status |
|---|---|---|
| Lines on hardware | 1 px lines read steady, do not break up far away; depth hides them behind walls and the pistol | OPEN until a boot |

## See also

- [Walk audio](walk-audio.md)
- [Level drawing on the PVR](game-render.md)
