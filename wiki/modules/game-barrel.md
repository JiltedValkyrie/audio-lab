---
title: Exploding barrels (game_barrel)
tags: [module, walk-demo, sh4, pvr, graphics, gameplay, audio]
updated: 2026-12-04
sources: [src/demo/walk/game_barrel.c/.h; src/demo/walk/game_render.c/.h; src/demo/walk/game_mirror.h; src/demo/walk/game_app.c; tools/barrel_check.c; Makefile GAME_BARREL; host sweep and stills]
---
# Exploding barrels (game_barrel)

**What you will learn:** where the four barrels stand, what a shot does to them, how body, fire and scorch are drawn and in which order, how the two in the flood show in the water, the build switch, and what they cost.
**For:** anyone moving a barrel, changing the blast look, or checking its cost.

Four plain steel drums stand in the walk level, two in the yard and two in the corridor to it. One pistol hit blows a barrel up: a clang, a blast, a short fire with sparks, a flash that lights the room, and a dark scorch left on the floor. A blast sets off a live barrel close by a moment later. Nothing respawns.

## Where they stand

A const table in `game_barrel.c` (`gb_place`): plan position and the fire's size scale. No bake, no level data change.

| Barrel | Room | Plan (x, y) m | Fire scale |
|---|---|---|---|
| B1 | R03 yard | (20.40, 9.40) | `FIRE_YARD` 1.0 |
| B2 | R03 yard | (19.75, 9.45): the chain pair with B1 | `FIRE_YARD` 1.0 |
| B3 | C10 corridor | (6.00, 0.62) | `FIRE_CORRIDOR` 1.0 |
| B4 | C10 corridor | (3.00, -0.62) | `FIRE_CORRIDOR` 1.0 |

`gb_init` finds each barrel's room (`gm_room_at`) and stands it on that room's floor, and marks it wet when its plan point lies inside a puddle's outline (`lv_puddle`, even-odd test): B1 and B2 stand in the yard's flood ([puddles](game-puddles.md)), B3 and B4 are dry. Only B1 and B2 lie within chain reach of each other (0.65 m); B3 and B4 are 3.25 m apart. `FIRE_CORRIDOR` is the one number to shrink the corridor fire (0.8 for 20 % smaller) should it feel too big on a TV: the corridor blast fills about a third of the frame from 3 m.

## A shot

- **Trace:** after `gg_fire`, the shot from the muzzle to its first hit (`h1`) is tested against every barrel not blown: the side (circle r 0.30 m, `GB_R_M`, from the floor to 0.90 m, `GB_H_M`) and the lid (from above). The nearest barrel before `h1` wins; a wall before the barrel wins over it.
- **Hit:** the shot's hit becomes the barrel point (kind wall, tag `LV_TAG_METAL`, radial normal; up on the lid), the ricochet and its ping are cancelled. So the impact sound is the metal clang and the shot's sparks sit on the barrel.
- **Blast:** the barrel is gone at once: body and collision off. The app posts the blast sound (`WALK_SND_BLAST`, oneshot) at the barrel's middle (0.45 m, `GB_MID_Z_M`), for a shot blast and a chain blast alike (`blew`, a bit a barrel each frame).
- **Chain:** each live barrel within 2.5 m (`GB_CHAIN_M`, centre to centre) gets a fuse of 0.15 s (`GB_CHAIN_S`) and blows on the frame nearest that time (at 60 Hz the 9th frame, 0.150 s).
- **Light:** a blast takes the muzzle light slot (`gv_light_t`, 8 m, warm) at 1.5 x the shot's peak (`GB_LAMP_PEAK` 2.4), decays x 0.80 a frame (`GB_LAMP_DECAY`) and is off under 0.02; it takes the slot only while it is stronger than the muzzle light. The flash also lights the relief cells around it, as the shot does.
- **Collision:** while a barrel stands, the player's body circle (0.3 m) is pushed out of it after `gm_update`, never further than the wall behind leaves room for (`gm_ray`).
- No damage, no knock-back, no ricochet off a barrel, no respawn.

## How it is drawn

All three parts stream their vertices through game_render's store-queue `put` (`pvr_dr_target`, `pvr_dr_commit`, the level's path): no vertex buffer in main RAM. Every shape is a convex polygon cut at the near plane and sent as one zig-zag strip; barrels in rooms the player cannot see (`gm_state_t` visible) or outside the view send nothing.

- **Body (opaque list):** 8 flat sides facing the eye (up to 4 drawn), grey 55/58/62 lit from one fixed direction, the foot darker (x 0.72), the lid x 1.18 when the eye is above it. No hoops. Under the level's own opaque header, after the level, sky and relief flat cells, before the pistol.
- **Fire (translucent, additive):** for 0.40 s (`GB_FIRE_S`), fading linearly, the two youngest fires at most (`GB_FIRES`). An outer irregular octagon fan facing the eye (8 triangles, 24 vertices; centre 235/120/35 to a dark rim 80/22/4; radius 0.45 to 0.95 m over 0.10 s), a hot core fan the same way (white 255/245/220 to 200/85/20, 0.45 x the outer radius), and 8 spark streaks (4 vertices each, 2.4 cm wide, head 255/165/70 to tail 110/40/8) flying out and falling under gravity. Centre 0.55 m over the floor. The rims' jitter is a fixed integer hash of corner and barrel: the same shape every run.
- **In the water:** a wet barrel's body is drawn a second time into the puddles' reflection target, seen from the mirrored state (`gb_draw_mirror`), colours x `GB_MIRROR_TONE` 0.60 at alpha `GB_MIRROR_ALPHA` 0.50 over the mirrored scene; the layer shows the target at up to 0.60, so the body reads at about 0.30 where the reflection is strongest. Same sides, no lid (the mirrored eye is below the floor). At most 32 vertices a frame (host sweep). Gone when blown.
- **No scorch in water:** a wet barrel leaves no scorch. Known result: both yard barrels stand in the flood, so the yard never shows a scorch; only the corridor barrels scorch, and there the floor is dark enough that it is nearly invisible. Lifting the scorch over the water (5 mm -> 11 mm, a second branch, about 16 B of text) was priced and not coded. `gb_tr_due` counts a wet blown barrel only while its fire burns.
- **Scorch (translucent, multiply):** under each dry blown barrel, from the blast on, for good. An irregular dark octagon (8 vertices) at `GB_SCORCH_KEEP` 0.70 of the floor's colour with a slight warm cast, then a soft band strip (18 vertices) out to an irregular rim that keeps the floor (white), 0.80 m (`GB_SCORCH_R_M`) jittered 0.80 to 1.20; inner radius 0.55 of it. 26 vertices a scorch, kept inside the room's plan by 2 cm, 5 mm over the floor (`GB_SCORCH_LIFT_M`). Rebuilt each frame from the hash: no table in RAM. The tile joints read through the whole patch; where the B1 and B2 scorches overlap the floor is multiplied twice (0.49 at 0.70; at 0.50 it was 0.25 and the joints vanished, the reason for 0.70).

**PVR headers and order.** Body: `hdr` (opaque list). Body in the water: `hdr_wet_body`, `pvr_poly_cxt_col(PVR_LIST_TR_POLY)`, blend source alpha and inverse source alpha (the context's default), depth write off, culling none, fog off; in the reflection target's own scene, a translucent list after its opaque list, vertices scaled from 640 x 480 to the target (`put_target`). Scorch: `pvr_poly_cxt_col(PVR_LIST_TR_POLY)`, blend source `PVR_BLEND_DESTCOLOR`, destination `PVR_BLEND_ZERO`, depth write off, depth compare greater, culling none, fog off (`hdr_scorch`). Fire: the shot effects' additive `hdr_tr` (source alpha, one; depth write off). Translucent submit order, autosort off: relief grey passes, relief apply passes, **scorch**, puddle reflection layer, torch, echo rings, **fire**, shot effects. The scorch lies under the puddle layer and under the fire.

**Dither must stay on.** The scorch's soft band is a slow gradient multiplied into the floor; in 16-bit colour without dither its eight corners show as contour steps (host 565 check). `vid_set_dithering(true)` in `game_app.c` must stay.

**Stills:** host renders of the real strips (yard idle, B1 blast, chain, yard scorch, corridor blast, corridor scorch) and a 3x scorch crop are in the look folder (`look/barrel/barrel_real_sheet.png`, `barrel_final_scorch_x3.png`).

## Build switch

`GAME_BARREL ?= 1` in the Makefile (default on): `-DGAME_BARREL=1` and `build/game_barrel.o`. `GAME_BARREL=0` builds without it; every object is then byte-identical to the tree before the barrels (78 of 78 objects of `src/demo/walk` and `src/core`, three builds: torch on, torch off, no audio; 2026-12-04). Since the flood, `GAME_BARREL=0` against HEAD 01ddbf7: 25 of 29 objects identical (debug info stripped); the four that differ are the flood's (game_mirror.o, level_data.o, game_app.o for the time argument, game_render.o +8 B only through the layer buffer's new size in game_mirror.h: HEAD's game_render.c built against the new headers is identical). The review's own run counts 33 objects with the library ones, 28 identical.

## Cost

| Item | Value | Status |
|---|---|---|
| Text (code and read-only data) | Objects: game_barrel.o 6,212 B (largest: fire draw 1,276, scorch draw 1,080, body draw 828, fan 528, shot test 472, near-plane cutter 372), game_render.o 6,886 -> 7,182 (+296), game_app.o 5,017 -> 5,261 (+244): sum +6,752 B. ELF: 425,444 -> 432,308 B (+6,864; .text +6,720, .rodata +144). The 112 B between: `gm_ray` (28 B) and `gm_room_at` (92 B) of game_move.o are now called from outside and stay in the image (the linker drops unused functions; with the barrels off nothing outside game_move calls them), +120 B, less 8 B of alignment. The estimate before the code was 2.2 KB: the near-plane polygon cutter and three separate streaming draws (body, scorch, fire) were not counted | MEASURED (sh-elf-size and sh-elf-nm, one set of flags: the Makefile's kos-cc line (`-O2 -Wall -Wextra -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno -DSH4DER_PL4NAR_HAVE_RTT -DGAME_TORCH=1 -DGAME_AUDIO -DGAME_GUST`, plus `-DGAME_BARREL=1` when on), `make -B` with `GAME_BARREL=0` and default, 2026-12-04) |
| bss | Objects: game_render.o 1,767 -> 1,807 (+40: `hdr_scorch` 32, `barrel_b` 4, `barrel_s` 4), game_app.o and game_barrel.o 0. ELF 138,092 -> 138,124 (+32: 8 B fell into alignment padding already there). Barrel state 92 B on the main thread's stack. The estimate was 4.2 KB: streaming needs no vertex buffer | MEASURED (same build) |
| rodata | inside the text above: ELF .rodata +144 B (place table 48 B, colours 9 x 12 B) | MEASURED |
| TA, worst frame | Since the flood: 8,960 B in C10, 7,680 B in R03 (no yard scorch); in the reflection target scene the wet bodies at most 32 vertices and a header, 1,056 B. Before: 9,024 B in C10, 8,960 B in R03 (body up to 96 vertices, scorch up to 120, fire up to 171; every set of blown barrels, two fires at full size, 294,912 views: R03 and C10, 0.5 m grid, 16 headings, 3 pitches). Unclipped: body 4 sides x 4 + lid 8, scorch 26, fire 80. The estimate was 8,480 B | MEASURED (host, tools/barrel_check.c) |
| VRAM, sound RAM | 0 (the blast sound was already in the bank) | FACT |
| Wet bodies and no scorch in water | text, object sum on the default variant (torch on) +732 B in this build (game_barrel.o 6,212 -> 6,692 +480: the puddle test, the mirror draw, the tone and alpha in the vertex; game_render.o +204: the second header and the target pass; game_app.o +48), ELF +736 B; +744 B in the review's own run (12 B not yet traced), bss +32 B (`hdr_wet_body`), state +4 B (`wet`) on the stack, VRAM 0 | MEASURED (sh-elf-size, make -B GAME_BARREL 0 and 1 on HEAD 01ddbf7 and on the new tree, 2026-12-04) |
| CPU | a frame: up to 4 bodies, 4 scorches, 2 fires cut and projected; a shot: 4 circle tests | FACT (code) |

## Tests

`tools/barrel_check.c` (in `tools/checks.py`): table (in a room, only the pair within chain reach), water (only the chain pair wet, no scorch in the water before or after the chain, nothing translucent due once the wet fires are out, a blown body leaves the reflection), trace order (barrel before wall, wall before barrel, nearer of two, lid, over the top, blown passes), chain timing (60 Hz steps), light decay, collision hold (16 walks into barrels, centres never closer than 0.60 m, never into a wall), strip counts, no vertex behind the near plane, and the TA sweep with the mirrored bodies (held to 48 vertices).

## Open

| Check | What to look for | Status |
|---|---|---|
| Scorch depth on hardware | the scorch at 5 mm over the floor, seen at a grazing angle from far down the corridor (the yard barrels leave none): no z-fight speckle; it is drawn without depth write over a floor at the same plane | OWED: z-fight check on hardware, grazing view |
| Blast on hardware | clang, blast sound, flash light, fire over 0.40 s, the chain 0.15 s later in the yard | OPEN until a boot |
| Corridor fire size | the corridor blast on a TV; `FIRE_CORRIDOR` 0.8 if it feels too big | OPEN until a boot |

## See also

- [Pistol and shot](game-gun.md)
- [Level drawing on the PVR](game-render.md)
- [Puddles](game-puddles.md)
- [Ledger: video memory](../hardware/ledger-vram.md)
