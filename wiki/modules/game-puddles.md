---
title: Puddles in the yard (wet patches, water tag)
tags: [module, walk-demo, sh4, graphics, audio, tool]
updated: 2026-12-04
sources: [tools/level_sky.py (puddle_rings, FLOOD_*, RIM_*, WET_*, LAYER_*, RIPPLE_*, FLOW_*); tools/level_bake.py; tools/mirror_check.c; src/demo/walk/game_ao.c; src/demo/walk/game_move.c; src/demo/walk/game_mirror.c/.h; src/demo/walk/game_render.c; src/demo/walk/level_data.h; third_party/sh4der-pvr/include/sh4der_pl4nar.h]
---
# Puddles in the yard (wet patches, water tag)

**What you will learn:** where the yard's puddles come from, how the bake builds their patches, how the wet tone, the soft rim, the water step and the reflection work, and what they cost.
**For:** anyone moving a puddle, changing the wet look, or adding the reflection layer.

A small puddle by the yard's entry and a flood over the yard's north-east lie on the yard floor (room R03). Each is a thin patch over the floor: the floor's own tile and light under a cool, dark wet tone, so the tile joints stay visible. The tone eases from full in the middle to half strength at the outline, so the rim is one step lighter than the core and the outline itself is a soft edge against the dry tile, by design. A step inside one is a water step. Over each puddle lies a translucent layer that shows the yard mirrored in the water: the walls, the towers, the far skyline and the lit windows, stretched down the puddle and broken into ripple strips.

## Where the numbers come from

`tools/level_sky.py` owns the puddles: `puddle_rings()` gives each puddle's name, centre, depth and two rings of corners (outer, and inner at `RIM_INNER` 0.72 of the way from the centre), plus the wet tone `WET_SCALE`, `WET_TINT_SHARE`, `WET_TINT` and the rim `RIM_SHARE`. It also writes them to `sky_puddles.txt` with the reflection layer's dials. `level_bake.py` imports the module, so the bake and the text file come from the same numbers.

| Puddle | Corners | Centre | Depth | Plan |
|---|---|---|---|---|
| entry | 14 | 15.50, 0.15 | 1.00 | x 14.77 to 16.26, y -0.66 to 0.97; 1.92 m2 |
| flood | 12 | 19.70, 9.20 | 1.00 | x 13.02 to 20.98, y 2.30 to 9.98; 34.97 m2 (full wet inside 28.69 m2) |

An outline is irregular and not convex, but every straight line from the centre leaves it once (star-shaped), so a fan of triangles from the centre fills it.

**The flood** replaced the small east puddle (12 corners, centre 19.30, 6.60, depth 0.88). Its outline is a fixed list in `level_sky.py` (`FLOOD_OUTLINE`, `FLOOD_CENTRE`, `FLOOD_DEPTH`), not a seeded ring:

- **Walls it touches:** the north wall along its whole length (y 9.98), the west wall from y 8.05 to 9.98 and the east wall from y 2.30 to 9.98. The runoff from those walls ends in it.
- **Waterline:** 8 corners across the yard between the west and east walls, broken in and out by up to 0.45 m about the line the water would take, so the edge does not read as a straight shadow.
- **Star shape:** every edge must face the fan centre. The larger the in-and-out, the smaller the area the centre may sit in. With 8 waterline corners the centre (19.70, 9.20) clears every edge by a margin of 1.75 (cross product, m2). With 12 waterline corners (16 in all) the margin falls to 0.31 and the centre is pushed into the north-east corner. Long, thin fan triangles from there cut into many more ripple pieces: the layer's worst frame rose to 2,027 vertices and 642 strips at one flow phase. 12 corners were chosen for that reason.
- **Rim:** the inner ring is each corner moved `FLOOD_RIM_M` 0.40 m toward the centre (at most 0.8 of the way), not a share of the radius as for a round puddle. A share of the radius would give a rim metres wide on the far corners and centimetres on the near ones.
- **Barrels:** B1 and B2 stand in it ([barrels](game-barrel.md)): their bodies show in the reflection, and their blasts leave no scorch.
- **Water step:** a step anywhere in the flood is a water step: about 35 m2 of the yard floor now plays the splash layer.

## The bake

- **Room:** a puddle belongs to the room whose plan rect holds its centre (R03 for both).
- **Patch:** `puddle_faces` makes fan triangles from the centre to the inner ring (full strength) and band quads from the inner ring to the outer (full to half strength), `PUDDLE_LIFT` 0.01 m above the floor, normal up. The floor under it stays whole: the patch is drawn over it and wins by depth.
- **Tile:** a patch face takes the material of the floor face under the puddle's centre, and `face_tex` gives it the same world-planar texture coordinates as the floor, so its joints lie exactly on the floor's.
- **Light:** a patch vertex casts no occlusion rays. It takes the colour the floor face under it drew at that spot, the blend of three of that face's corners (`lv_blend`, the same table as the panel walls' cut points; see [occlusion](game-ao.md)).
- **Not an occluder:** the patch gives no box. Boxes stay 582. The patch triangles go to the light tool with the rest of the level, but every other vertex's light parts come out the same as without them (MEASURED: all 3,889 other vertices equal in position, texture coordinates and light parts).
- **Tables:** `lv_wet_vert` (each patch vertex with its puddle and strength: 255 in the middle, 128 on the outer ring), `lv_wet` (the tone at depth 1), `lv_puddle` (room, centre, depth and the outer corners, at most `LV_PUDDLE_MAX` 16).

## At start and while walking

- **Wet tone:** after the occlusion bake and the blend, `wet_floor` in `game_ao.c` makes each patch vertex wet: colour x (1 - depth x 0.38), then depth x 45 % of the way to (25, 32, 58), and of that only the vertex's strength. The outer ring is at half strength (`RIM_SHARE` 0.50): there is no ring at 0 beyond it, so the wet tone ends at the outline at half its full step, a soft edge rather than a fade to dry, by design. The storm flash scales the patch with the floor.
- **Water step:** `gm_floor_tag` returns `LV_TAG_WATER` when the point lies in a triangle of a puddle's fan (centre, corner k, corner k + 1). The audio thread plays the splash layer on that tag (walk-audio.md).

## The reflection

`src/demo/walk/game_mirror.c` (maths, builds on a PC) and `gr_mirror` in `game_render.c` (PVR). The dials come from `level_sky.py` through the bake (`lv_layer`: lift, gain 8.0, tint 140, alpha cap 0.60, smear 4.0, ripple strips 0.40 m, 1 texel, outline share 0.50, flow heading 30 degrees as the unit vector (0.500, 0.866), flow speed 0.25 m/s).

- **Mirrored view:** the player's state with the eye mirrored about the water plane (z = the patch lift, 0.01 m) and the pitch negated. `gv_build` of that state is the reflection seen upside down, which is the row order the target wants. Floors face away and drop out; no muzzle light; the storm flash is kept. The sky rings and stars are left out: the background colour (the sky's top band) stands in.
- **Target:** 128 x 64 RGB565, its own render-to-texture scene before the screen's, the level and sky strips scaled from 640 x 480. Only on frames with a puddle in view. The level goes in untextured: each strip's vertex colour times its tile's mean colour (worked out from TILES.BIN at load). At 128 x 64 a tile falls far under one texel a pixel and point sampling turned the walls to speckle that would crawl while walking; the mean keeps the tone. The skyline keeps its window tile.
- **Layer:** each puddle as a fan from its centre to its outline, 2 mm over the patch (`GMI_LAYER_RISE`), so the greater-or-equal depth test passes and a wall in front hides it. A point in the water plane looks itself up: u = its screen x / 640, v = 1 - its screen y / 480. Then v is pulled toward the puddle centre's v by the smear (the picture stretched 4 times down the puddle).
- **Ripple strips that flow:** each fan triangle is cut at the near plane, then into slabs 0.40 m wide (`RIPPLE_M`) across the flow heading (`FLOW_HEADING_DEG` 30: 0 is north, +y; positive turns toward east, +x), counted from the puddle's centre. A point's flow coordinate is its distance along the heading on the floor; in camera space that is a dot product with the heading turned into the camera (`fd`), so the slabs are fixed on the floor whatever the view and do not turn with it. The slabs move along the heading at `FLOW_SPEED_MPS` 0.25 m/s: the phase is the time in milliseconds modulo one period of two strips (2 x 0.40 / 0.25 = 3.2 s), in whole milliseconds, so it never drifts and the wrap is seamless (two strips on, the odd-even pattern is the same). Every other slab looks up 1 texel to the side (`RIPPLE_TEXELS`; going to 2 only if the TV shows dead water). The gust schedule reads the same heading ([gust schedule](walk-gust.md)), so the wind and the water run the same way.
- **Lookup straight:** the texture coordinate is a screen position, which the PVR walks in perspective. A flow slab does not bound the view depth across it the way a view-depth slab did, so a slab piece whose depth ratio is over 1.25 is halved at its deepest edge (`sh4der_pl4nar_tri_split`, at most `GMI_SPLIT_DEPTH` 2 times).
- **Caps:** the layer buffer holds `GMI_MAX_VERTS` 1,920 vertices and `GMI_MAX_STRIPS` 640 strips. The worst frame found was 1,777 vertices and 580 strips (host sweep below, 64 flow phases), so the caps leave about 8 % for views between the sweep's grid points. A piece that does not fit is dropped and counted (`dropped`); the sweep found none.
- **Zero-area corners dropped:** a slab piece is a convex polygon sent as one strip in zig-zag order. The cut often leaves a corner on the line between its neighbours (a slab edge passing through a corner, or the same point twice), and a strip triangle over such corners has no area: the PVR draws it as a line of pixels, and on the translucent layer that line sits on a slab edge inside the puddle, horizontal on screen, blended twice. So before a piece goes out, each screen corner whose triangle with its two neighbours has under 0.5 square pixels of twice-area (`sh4der_tri_area_px_ok`, `SH4DER_GUARD_MIN_AREA2_PX`, which also fails non-finite points) is dropped, again until every corner passes, and a piece left with under 3 corners is not sent. The test is on a corner and its two neighbours; a strip triangle over corners that are not neighbours is not tested, so the guarantee is per corner, and the sweep below found no strip triangle under the limit left (207,360 views). No strip runs and no culling change are needed.
- **Barrels in the water:** in the target scene, after the level and sky, the barrel bodies that stand in a puddle (B1, B2 in the flood) are drawn from the mirrored state (`gb_draw_mirror`), colours x 0.60 (`GB_MIRROR_TONE`), at alpha 0.50 (`GB_MIRROR_ALPHA`) over the mirrored scene, in a translucent list of that scene (`hdr_wet_body`: source alpha, inverse source alpha, no depth write). The layer then shows the target at its own alpha (up to 0.60), so a body reads at 0.50 x 0.60 = 0.30 where the layer is strongest: the 0.30 of the approved stills. At most 32 vertices a frame (host sweep), held to 48 by the check.
- **Alpha:** Schlick Fresnel of the water (F0 0.0204, `sh4der_pl4nar_fresnel`) x the gain, capped at 0.60, times 1 at the centre and 0.50 at the outline (the soft rim).
- **Switches:** `GMI_ON` 0 turns the pass and the layer off (the boot can compare frame times). `GMI_LAG` 1 draws the target after the screen's scene, and the next frame's layer reads it, one frame late.

## Checks

| Check | Result | Status |
|---|---|---|
| Patch against floor by depth, float 1/w | 182,061 overlapping pixels (eye 1.6, 1.0 and 0.5 m, patch 2 to 30 m away, pitch 0 to -0.6): the floor never wins; the patch's smallest lead is 0.63 % of 1/w (lift / eye height, the same at every distance; float steps are about 1e-7) | MEASURED (host, float32) |
| Water tag | against an even-odd crossing test of each outline on a 1 cm grid: entry 0 of 31,280 points differ, east 1 of 12,768 (a point on an edge); the old corner spot is the floor's own tag | MEASURED (host) |
| Stills | four yard views: soft rim, joints visible, no new cracks | OBSERVED (host render) |
| Halving limit 2 against 4 | 512 yard views (8 spots x 16 headings x 4 pitches, 223 with a puddle in view): the same layer at both, no slab piece needs halving from the eye height (the slabs keep every ratio under 1.25) | MEASURED (host) |
| Reflection stills | four yard views with the target (host renderer: mirrored build into 128 x 64, bilinear lookup, blend, depth greater-or-equal) | OBSERVED (host render) |
| Flood stills | the screenshot view, inside the yard and at the barrels: broken waterline, soft rim, joints through it, mirrored barrels at 0.30 and x 0.60 (host renderer, flow strips at 0.40 m) | OBSERVED (host render) |
| Flood bake | the same level as the scratch bake the stills came from, but for the `lv_layer` line (flow heading and speed); vertex and face counts as before (4,071 and 1,145: the flood has the 12 corners of the puddle it replaced) | MEASURED (bake diff) |
| Layer caps | tools/mirror_check.c: 20,160 standing yard views (0.5 m grid, 16 headings, 4 pitches) x 64 flow phases (every 25 ms of the 1.6 s it takes to move one strip): no strip dropped, every vertex finite and in front, alpha within the cap; worst 1,777 vertices, 580 strips, mean 630 vertices where a puddle is in view. At phase 0 alone (still water): 1,688 and 553, the figure first sent before the phases were swept | MEASURED (host, in tools/checks.py) |

## Cost

| Item | Value | Status |
|---|---|---|
| Vertices, faces | 4,071 vertices, 1,145 faces (the floor whole again: 3,889 and 1,093 without puddles; +182 vertices and +52 faces for the patches) | FACT (bake) |
| ELF text | 407,832 B: +3,460 B against the cut floor of the first stage (patch vertices own their corners: 182 x (16 + 6) B, blends 182 x 12 B, wet list 182 x 4 B, outlines 2 x 148 B; the cut pieces gone) | MEASURED (sh-elf-size, KOS build) |
| bss | +256 B (`lv_col` 64 more vertices) | MEASURED |
| Occlusion bake | 3,339 vertices cast rays, 3,325,504 box tests (576 fewer than the cut floor), boxes 582 | MEASURED (host) |
| TA | the patches: 182 vertices x 32 B = 5,824 B with both in view, sent as loose triangles and quads | FACT (count) |
| VRAM, sound RAM | 0 | FACT |
| CPU | 182 vertices once at start; a step: 26 triangle tests at most | FACT (code) |
| Reflection, ELF text | 407,832 -> 413,148 B (+5,316: game_mirror.o, the used part of sh4der_pl4nar.o and sh4der_pvrx.o, the pass and layer in game_render.c and game_app.c, `lv_layer` 32 B; +512 of it for the untextured reflection and the anchored strips) | MEASURED (sh-elf-size, KOS build 2026-12-04) |
| Reflection, bss | 117,100 -> 128,300 B (+11,200: the layer buffer 448 x 24 B, 1.25 x the worst 354 measured, + 128 strip lengths, the target and header, the tile tones 27 B) | MEASURED |
| Reflection, VRAM | 16,384 B (the target) | FACT (format size) |
| Flood and flow, ELF text | Object sum on the default variant (torch on) +656 B: the flow cut and phase in game_mirror.o +632, `lv_layer` +12, the time argument +4, the layer's field offsets in game_render.o +8 (only through the new header); ELF 425,444 -> 426,096 B (+652, alignment -4); no switch: always paid | MEASURED (sh-elf-size, KOS build 2026-12-04, against 01ddbf7) |
| Flood and flow, bss | 138,092 -> 174,444 B (+36,352: the layer buffer 1,920 x 24 B + 640 x 2 B = 47,360 B against 11,008 B). Paid on every build: there is no switch for the flood | MEASURED |
| Main RAM free at load end | 16,777,216 B - 65,536 B below the load address - ELF 614,036 B (text 433,696 + data 5,832 + bss 174,508, default build) = 16,097,644 B before the KOS thread stacks and the audio heap: about 14.1 MB over the 2 MB gate on this model; the true figure is the boot line `GAME: RAM free ... at load end` | COMPUTED; boot OPEN |
| Level strips after the flood | worst screen view 1,467 vertices (R01), unchanged; mean 181 -> 182 (207,360 views, every room) | MEASURED (host sweep) |
| Flood and flow, TA | the layer: worst 56,896 B measured (1,777 vertices and its header), bound 61,472 B at the cap; the barrel bodies in the target scene 1,056 B | MEASURED (host); COMPUTED (cap) |
| Reflection, TA | target scene: at most 430 vertices, 13,760 B + headers (mean 146); layer: at most 354 vertices, 11,360 B with its header (mean 166, 95 strips at most; with the strips anchored to the puddle: at most 351, 11,264 B, mean 171, 96 strips, none dropped) | MEASURED (host, 512 yard views) |
| Zero-area guard on the layer | text +236 B (game_mirror.o 3,044 -> 3,280, same flags), bss 0, stack +192 B (8 screen corners of 24 B); at most one corner test a layer vertex a frame. Over the 207,360-view host sweep (layer drawn in 44,056 views): strip triangles under 0.5 px^2 twice-area 2,473,472 -> 0, of them over 8 px long 275,233 -> 0 (249,752 near-horizontal), repeated corners 610,692 -> 0; layer vertices 10,891,477 -> 5,599,561 in all, worst view 435 -> 410 (13,952 -> 13,152 B TA). The level strips and the mirror target scene are not changed; the sweep counts the target only in views where the layer is drawn, 90 fewer after (their pieces were all zero-area), so its tally moved a little: 3,817,968 -> 3,813,684 triangles, 706,054 -> 705,970 under the limit, 207,473 -> 207,390 over 8 px, repeated corners 138,718 -> 138,635 | MEASURED (sh-elf-size; host sweep 2026-12-04) |
| Reflection, CPU | mirrored build on a PC 0.63 of the frame's own build (17.4 against 27.6 us); layer build 1.3 us on a PC. On the SH-4: the boot line `MIRROR: pass <ms> ms ...` | MEASURED (host); SH-4 OPEN |
| Reflection, PVR | about 3.2 ms a pass whatever the target's size, in another demo on one hardware unit (SH4DER-PVR ledger PVR-174, PVR-175); here OPEN | REPORTED |

## Checks on the first boot

| Check | What to look for | Status |
|---|---|---|
| Depth shimmer at range | walk the yard and look at both puddles from near (1 m) out to the far end of the yard, standing and looking low: the patch must hold steady over the floor at the 1 cm lift, no flicker or floor showing through in strips | OPEN |
| Rim | the outline reads as a soft edge, one step lighter than the core, joints visible through it | OPEN |
| Water step | a step inside either puddle plays the splash layer; a step just outside does not | OPEN |
| Storm flash | the patches lift with the floor on a strike, no seam at the outline | OPEN |
| Reflection | the yard upside down in both puddles, the right way round left to right, moving with the view; no layer through a wall in front; frame time with `GMI_ON` 1 and 0; the `MIRROR:` line | OPEN |
| Frame time | with a puddle in view the frame adds the layer build, a second `gv_build` (the mirrored view), the target scene and its PVR render before the screen's; compare `GAME: frame ... ms` with `GMI_ON` 1 and 0 standing at the same spot, and read the `MIRROR: pass` ms | OPEN |
| Windows in the reflection | the lit windows are 1 to 2 texels in the target: watch for twinkle while walking; if so, a bilinear copy of the sky header for the reflection only (32 B, no video memory) | OPEN |
| Ripple strips | the strips stay on the floor while walking and turning, and run north-north-east with the water at a slow walk's pace | OPEN |
| Flow read | the moving strips read as water running toward the walls, not as a crawl or shimmer; 2 texels (`RIPPLE_TEXELS`) only if the water looks dead | OWED: flow read on hardware |
| Flood depth | the flood patch (35 m2) at a grazing view from the yard's south end, standing and crouched: no z-fight speckle of floor through the patch, nor of the layer | OWED: z-fight on a 35 m2 patch at grazing view |
| Mirror pass time | the `MIRROR: pass` ms with the flood in view, and `GAME: frame` ms with `GMI_ON` 1 and 0 at the same spot | OWED: mirror ms on hardware |
| Light on the flood | the flood's patch takes its light only at its corners, rim and centre: Gouraud across triangles metres long may not follow the floor's light under it (a blotch, or a lamp's pool lost). If so: split the patch on a 1 m grid in the bake | OWED: light blotch at boot, 1 m grid split if seen |
| Through a doorway | the towers' feet below the floor line could show in the reflection where the mirrored view looks out through an opening (no floor beyond to hide them) | OPEN |

## Next

| Stage | What | Status |
|---|---|---|
| Mirror pass and layer | see "The reflection" above | CODED |
| Mirror pass cut to the puddles | narrow the mirrored view to the puddles' screen box, so fewer vertices go to the target scene | OPEN |
| Patch as joined strips | about 2.8 KB TA instead of 5.8 KB, if the yard's TA gets tight | OPEN |
| Boot | the patches and the splash step on hardware | OPEN |

## See also

- [Night sky and skyline](level-sky.md)
- [Occlusion baked at start](game-ao.md)
- [Walk audio](walk-audio.md)
- [Storm over the yard](game-storm.md)
