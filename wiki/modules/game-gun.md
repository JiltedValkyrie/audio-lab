---
title: Pistol and shot (game_gun)
tags: [module, walk-demo, sh4, graphics]
updated: 2026-12-04
sources: [src/demo/walk/game_gun.c and game_gun.h at commit 968aba6; src/demo/walk/game_view.h; src/demo/walk/game_app.c]
---
# Pistol and shot (game_gun)

**What you will learn:** what the walk demo's pistol module owns, the numbers it runs on, why some lines are written the way they are, and what it costs.
**For:** anyone changing the pistol, the shot trace, the tracer and spark effects, or the ricochet sound timing.

The module traces each shot from the eye along the view to the first wall, floor or ceiling face (open sky: a miss), mirrors it once off that surface (the ricochet), ages the kick, the effects and the muzzle light every frame, and builds two batches of screen-space strips: the opaque pistol and the additive tracer, sparks and muzzle flash. It does no drawing and calls no KOS function; the walk demo's renderer draws the batches.

## What it owns

- One `gg_state_t` per pistol, held by the caller: kick and effect ages (s), the last shot (hit, ricochet landing, muzzle position), the muzzle light (strength, position, room) and the pending ricochet sound.
- No globals. The two batches (`gg_batch_op_t`, `gg_batch_tr_t`) are the caller's.

## Calls it makes

- SH4ZAM: `shz_sincosf`, `shz_sqrtf`, `shz_invf_fsrra` (FSRRA reciprocal), `shz_lerpf`, `shz_dot6f`, `shz_vec2_magnitude_sqr`, `shz_fminf`, `shz_fmaxf`.
- Walk demo: `gm_ray_n` and `gm_floor_tag` (game_move) for the wall and floor tests.

## Call order

`gg_init` once. Each frame: `gg_reload` on its button; `gg_step(dt)`, then post the sounds of `cues`; `gg_fire` when the trigger is pressed (it returns 0 when empty or reloading); `gg_ping_due`, and when it returns 1 post the second impact sound at the ricochet's landing; `gg_light` into `gv_build`; `gg_build`, then draw the opaque batch after the level and the additive batch in the translucent list (source: game_app.c, the frame loop).

## Claims

| Claim | Status | Evidence | Source |
|---|---|---|---|
| The pistol is projected with a 70 degree horizontal field (focal 457 px), not the level's 75 degrees (focal 417 px), because the model was posed at 70 degrees. | FACT | constants in code | game_gun.c GUN_FOCAL; game_view.h GV_FOCAL |
| The pistol's depth key is 1 / y + 7.0 and the flash's 1 / y + 7.2; the level never passes 1 / 0.15 m = 6.7 (near plane), so no wall covers the pistol. | FACT | constants in code | game_gun.c GUN_DEPTH, FLASH_DEPTH; game_view.h GV_NEAR |
| The kick settles in 0.07 s (4 frames at 60 Hz); the tracer, ricochet tracer and sparks fade over 0.10 s. | FACT | constants in code | game_gun.h GG_KICK_S, GG_FX_S |
| Shot range 60 m, ricochet range 12 m; the ricochet starts 0.02 m off the surface. | FACT | constants in code | game_gun.h GG_RANGE_M, GG_BOUNCE_M; game_gun.c BOUNCE_LIFT_M |
| What a shot meets: the walls (2D segments) only up to the top of the shooter's room (room box top; the yard's walls are 4 m), the floor plane z = 0, and every raised level face of any room (normal not upright, some corner over 0.05 m: ceilings, the C07 slopes), from either side; the bounce normal is the face's, turned to the shot; the floor plane's hit takes the floor tag, a raised face's tag 0. A hit on any of them posts the impact sound; a miss posts none. Open sky has no face: a shot into it, or over a wall top, misses: the tracer runs out to 60 m, no spark, no impact sound, no ricochet. | FACT | host checks (scratch tools, not in the repo): sweep of 483,840 shots (every room, eye every 0.5 m, 16 yaws, 14 pitches): yard straight up and 60 degrees misses, C07 slope hit at 2.84 m, R01 at 8 m; no shot from a roofed room leaves through a roof except over R05's north half (below); each of the 6 upward raised faces (C07's slopes) shot at its centre: hit as floor kind, its own normal, tag 0; all 317 raised faces convex and flat to 1 mm (the inside test needs convex faces) | game_gun.c trace, surface, raised, in_face |
| R05's mesh has one ceiling face, y -17..-15; its plan runs to y -13: 2 x 2 m with no roof face. Shots there fly out. The shot follows the mesh; the fix is in the level. | MEASURED | host face list; 356 sweep shots, all over that patch | level_data.c R05 |
| Cost of the surface test: once a shot (and its ricochet), all 1,145 faces, about 300 of them raised. Per frame 0. | ESTIMATE | about 20,000 float operations a shot, under 0.1 ms, from the operation count | game_gun.c surface |
| The muzzle light starts at 1.6, is multiplied by 0.55 each frame (per frame, not per second) and is cut at 0.12 s; 0.55 to the 7th is about 1.5 %. | ESTIMATE | 0.12 s at 60 Hz is 7.2 frames; the decay figure is arithmetic | game_gun.h GG_LAMP_PEAK, GG_LAMP_DECAY, GG_LAMP_S |
| The flash brightens the pistol by x (1 + 0.5 x light). | ESTIMATE | the 0.5 was set by eye; no look test recorded | game_gun.h GG_LAMP_VIEW |
| The ricochet's landing sound (second impact, id 1) is due 0.060 s after the first impact, so the two read as two sounds. | FACT | constant in code | game_gun.h GG_PING_S |
| The tracer is a camera-facing triangle 0.12 m wide at the head, its far end cut at the near plane, after KATAM4RI's P365 tracer (rs_tracer, rs_draw_tracers). | FACT | code | game_gun.c tracer() |
| The pistol model is KATAM4RI's rs_model_p365, converted by tools/gun_model.py into gun_data.c; model axes x right, y depth, z up. | FACT | code | gun_data.c; game_gun.c build_flash |
| `world_to_cam` keeps its three dot products written by hand: with `shz_dot6f` the compiler stopped inlining it at its 5 call sites and fused a different product, which moves the tracer and sparks by the last bit. | FACT | SH-4 disassembly of the old and new objects, 2026-12-04 | maths pass review, commit 968aba6 |
| Batches: pistol 24 quads, 96 vertices (3,072 B of TA data); effects at most 40 vertices in 16 strips. | FACT | array sizes in code | game_gun.h GG_OP_VERTS, GG_TR_VERTS |
| Fire frame at the spawn pose: level 25,280 B + pistol 3,072 B + effects 736 B + 64 B headers = 29,152 B of TA data. | ESTIMATE | host sweep of the view and pistol code, 2026-12-04 (a host run, not the SH-4 hardware) | host sweep, 272,448 poses |
| A maths change is checked by a host sweep of the module's output: built strict (no -ffast-math) the sweep must be word-identical to the old code; built with the SH-4 build's flags (-ffast-math -ffp-contract=fast) the old and new outputs may differ only by contraction, bounded in ulp. The maths pass: strict identical; fast-math 13,060 of 25.4 M words differ, at most 128 ulp, relative 8.1e-6, absolute 0.000244. | MEASURED | host sweep, 2026-12-04 | maths pass review |
| RAM: state about 128 B; batches 1,584 B (pistol) and 672 B (effects); VRAM 0 B. | ESTIMATE | struct sizes | game_gun.h |
| Code: game_gun.o text 4,215 B after the style pass (4,227 B before); 2,400 B of pistol model constants in gun_data. | FACT | object size from the SH-4 build, 2026-12-04 | build of src/demo/walk/game_gun.c |
| The first style pass gives the same results as the code before it on the SH-4: six functions byte-identical; tracer, gg_fire and gg_build differ in registers and order, and a symbolic run matches every path (tracer 22, gg_fire 16, gg_build 279 whole, the pistol loop to 2 full passes and part of a third, 81 of 8,581 states after the loop). Limits: no pointer aliasing assumed, fsrra and fsca taken as opaque. | MEASURED | symbolic run over the SH-4 disassembly, 2026-12-04 | game_gun.c |
| The second style pass has one behaviour change: the effects' fade test is written `!(fade > 0)` again (the first pass had `fade <= 0`), so a NaN fade skips the effects, as before the first pass. With the project flags (-ffast-math: no NaN assumed) both forms build to the same object; a strict -O2 build differs (gg_build). | MEASURED | sh-elf-gcc, object with and without the change, 2026-12-04 | game_gun.c build_shot_fx |
| The rest of the second style pass (named constants, docs, `_Static_assert`, chained assignments split) changes no behaviour: the object is byte-identical except that the split assignments store the same zeros to distinct fields in another order. Proof: the new file with only those splits rejoined builds byte-identical to the first pass, relocations included. | MEASURED | sh-elf-gcc -O2 with the project flags, objdump, 2026-12-04 | game_gun.c, game_gun.h |
| gun_data.h: tools/gun_model.py writes gun_data.c, KATAM4RI's rs_model_p365 in the mock's pose, all const. One face (`gun_quad_t`) = 4 corners in view space metres from the eye (x right, y forward, z up) at rest (p0) and at full kick (p1), one flat colour: 100 B. `gun_muzzle0` / `gun_muzzle1` = the slide's front at rest and at full kick. | FACT | struct size, code | gun_data.h |
| The style pass of gun_data.h (header, one field a line, numbers moved here) changes no byte of any src object. | MEASURED | sh-elf-gcc -O2 with the project flags, objdump, 2026-12-04 | gun_data.h |
| `build_pistol` writes up to 4 vertices a strip and checks only the strip count: a compile-time assert holds GG_OP_VERTS >= 4 x GG_OP_STRIPS. | FACT | code | game_gun.c |
| Magazine: 10 rounds (`GG_ROUNDS`, the owner's count; no round kept in the chamber). `gg_fire` shoots only with a round and no reload running, else returns 0 and changes nothing. The slide locks back on the last shot. A trigger pull on an empty gun with no reload running posts the dry click (`WALK_SND_DRY`) at the muzzle. | FACT | code | game_gun.c gg_fire; game_app.c |
| Reload (`gg_reload`, D-pad left, refused when full or running), seconds from the press: magazine out 0.10 (sound `WALK_SND_MAG_OUT`), falls out of frame by 0.35 (ease-in, a fall), the new one starts up 0.60 and seats at 0.85 (ease-in; `WALK_SND_MAG_IN`), the seat bumps the pistol up 2.5 mm over 0.10 s (`GG_BUMP_M`, `GG_BUMP_S`), done 1.00 with rounds left; from empty the slide is let go at 1.25 (`WALK_SND_SLIDE`), snaps home in 0.10 (ease-in) and the reload is done at 1.40. Sounds are cues (`gg_state_t cues`) the caller posts at `gg_muzzle`. | FACT | constants in code | game_gun.h GG_MAG_*, GG_SLIDE_*, GG_RELOAD_* |
| The reload moves quads, it adds none: tools/gun_model.py writes the slide's and the magazine base's quad runs (`gun_slide_q` 0 + 3, `gun_mag_q` 15 + 3) and their moves at rest in view space: magazine 0.14 m down the grip's rake (lifted, just out of frame), slide 0.020 m back. The magazine base takes the grip's material one step lighter (x 1.3, `MAG_LIGHT`), not the model's black, so it reads against a dark floor. The factor is applied to each face's own shading, and the base's three kept faces face the same ways as the grip's three, so each is the grip face x 1.3, truncated: 0x191b1f -> 0x202328, 0x3d414b -> 0x4f5461, 0x191a1f -> 0x202128 (0x434853 is the frame's top face, not the grip's). TA unchanged. | FACT | code | gun_data.c |
| At rest the magazine base's quads lie under the screen's bottom edge (first corner at screen y 553 of 480), so the reload lifts the whole pistol into view: 0.04 m in and 0.10 m up (`GG_LIFT_X`, `GG_LIFT_Z`), up over the first 0.15 s and down over 0.15 s (both ease-out, `GG_LIFT_S`), exactly at rest by 0.90 s with rounds left and 1.30 s from empty (`GG_LIFT_END_S`, `GG_LIFT_END_DRY_S`), so the slide snaps (1.25-1.35 s) on a settled pistol and the next shot starts from rest. Lifted, the slide stands about 122 px higher and the seated magazine is in view; the dropped one leaves the bottom edge. The slide lock alone is about 10 px. | MEASURED | host check reload_ck and stills, 2026-12-04 | game_gun.c lift_of, build_pistol |
| Reload host check: 10 of 12 pulls fire; cues at 0.100, 0.867, 1.267 s at 60 Hz; from empty done at 1.417 s, with rounds 1.017 s; no fire during a reload; the falling magazine goes up to 132 px further below the slide than seated; the pistol rises 125 px; magazine and slide back at home after; the whole pistol pose equals rest to 0 px from 1.36 s on and at the end (from empty), after a reload with rounds left, and over 12 frames of the first shot after a reload against a shot from rest. | MEASURED | host check, 2026-12-04 | game_gun.c |
| Reload cost: game_gun.o text 5,083 -> 6,223 B (+1,140; the lift +224, the look pass +12, the earlier settle +8), game_app.o +296 B (the cue posts, dry click, button), rodata +40 B (gun_data.c runs and moves), bss 0, `gg_state_t` +16 B on the caller's stack; TA 0, VRAM 0; sound RAM per walk-audio.md. | MEASURED (sh-elf-size, each object against commit 7658e75 with the same flags, torch off, 2026-12-04); rodata COUNTED | game_gun.c, game_app.c, gun_data.c |

## Open

- The flash's brightening factor (0.5) has no recorded look test. Test: a side-by-side still of the pistol at the fire frame with 0.25, 0.5 and 0.75.

## Related

- [The maths rule](../methods/maths-rule.md)
- [Host test first](../methods/host-test-first.md)
