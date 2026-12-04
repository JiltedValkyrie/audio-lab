---
title: Night sky and skyline of the yard (level_sky)
tags: [module, walk-demo, graphics, pvr, tool]
updated: 2026-12-04
sources: [tools/level_sky.py; tools/sky_pack.py; src/demo/walk/game_render.c; src/demo/walk/game_view.c; level export v5 (room R03 without a ceiling); host mock renders of the generator's own output; host renders of game_view's sky strips]
---
# Night sky and skyline of the yard (level_sky)

**What you will learn:** what the yard's night backdrop is made of, the file format the generator writes, what it costs on the PVR, and why each part is built the way it is.
**For:** anyone drawing the backdrop in the walk demo, changing its look, or checking its memory cost.

Room R03 of the walk level has no ceiling: it is a yard, open to a night sky with a city skyline round it. `tools/level_sky.py` makes the whole backdrop from numbers: sky bands, stars, two rings of buildings and one small window texture. Nothing in it moves and nothing is computed per frame. No picture or model file is involved, so nothing of it is stored in git except the generator.

## What the generator writes

Run `python tools/level_sky.py <out dir>`. Both files are build output.

| File | Content |
|---|---|
| `sky_windows.ppm` | 64 x 64 RGB (P6). Row 0 is v = 0 (bottom). One texel is one window bay, 1.2 m wide and 1.4 m tall. |
| `sky_mesh.txt` | The geometry as text, metres, level axes (x east, y north, z up), colours 0..255. |

`sky_mesh.txt` has four sections:

- `bg R G B`: the top band of the sky. It is the frame's background colour and has no vertices.
- `flat N`, then N lines of 4 x (`x y z R G B`): untextured quads with a colour a vertex (Gouraud), opaque.
- `tex N`, then N lines of 4 x (`x y z u v`): quads with the window texture, texture times white, opaque. `u v` count tile repeats and pass 1.0, so the texture must repeat.
- `tri N`, then N lines of 3 x (`x y z`) and one `R G B`: the stars, flat colour, opaque.

The tool also writes `sky_puddles.txt` for the planar reflection. It holds the entry puddle and the flood over the yard's north-east (which replaced the east puddle) as non-convex shapes; a third puddle, by the corner, was dropped earlier. The level bake reads the same shapes (`puddle_rings()`) for the wet floor patches and the water tag of the step sound. The file has: a `wet` line (the wet floor's tone: floor colour x 0.62, then 45 % of the way to (25,32,58)), a `layer` line (gain 8.0 on the Fresnel share, grey tint 140 of 255, largest alpha 0.60, the mirrored picture stretched 4 times down the puddle, ripple strips 0.40 m wide across the flow with every other strip looked up 1 texel aside; the flow's heading `FLOW_HEADING_DEG` 30 (0 toward plan +y, north; positive toward +x, east: the same direction as the gust table's dir 0 toward +z and positive toward +x, since the gust and weather library's +z is the plan's +y) and speed `FLOW_SPEED_MPS` 0.25 m/s live in the same file and reach the game through the bake's `lv_layer`, and the gust bake reads the same heading) a `rim` line (the wet tone is full inside 0.72 of the way from the centre to a corner; at the corner it is 50 % of the way back to the dry floor's colour) and one `puddle NAME N CX CY D x y ...` line a puddle: N outer corners on the floor, anticlockwise seen from above, the centre, and a depth D that scales the wet darkening (1.00 for both). An outline is irregular (14 corners at uneven distances round the centre for the entry puddle; for the flood a fixed list of 12 corners against three walls with a broken waterline, its rim `FLOOD_RIM_M` 0.40 m inside, see [puddles](game-puddles.md)) and not convex, but every straight line from the centre leaves it once, so a fan of triangles from the centre fills it. The wet tone multiplies the floor's own picture, so the tile joints stay visible inside a puddle. Both have open yard behind them, so the skyline lands in them. A puddle near a wall can only ever mirror that wall: the mirrored ray must clear the wall behind the puddle.

A quad's vertices are in strip order (bottom left, bottom right, top left, top right, seen from the yard). The first 64 flat quads are the four sky rings, 16 quads each, in ring order, so a renderer may join each ring into one strip.

The output is the same bytes on every run: all choices come from a fixed integer hash.

## In the game: SKY.BIN, loader, draw

- **Disc file:** `tools/sky_pack.py` imports the generator and writes `SKY.BIN` (build step in `tools/build.ps1`, next to `TILES.BIN`): a 16 B header (`SKY1`, background colour, the three counts), the window tile as 64 x 64 RGB565 twiddled (8,192 B, row 0 = v 0, as `level_tex.py`), then the flat quads (x y z float + colour, 64 B a quad), the textured quads (x y z u v, 80 B a quad) and the stars (48 B each). 18,928 B for the current backdrop.
- **Load (`game_render.c` `load_sky`, once at start):** the tile into video memory with an opaque header, point sampled, repeat; the mesh (10,720 B) into main RAM, kept and handed to `game_view` (`gv_sky_mesh`); the background colour set to the top band. A missing, short or wrong file leaves the old plain background and no sky.
- **Build (`game_view.c` `sky_build_`, a frame):** only when the open-top room (`gv_sky_t.room`, the room the sky flash uses) is in view. Every quad and star is put through the view matrix; one wholly behind the eye or outside one side plane is dropped, one wholly in front is dropped when its screen box misses that room's portal rectangle, and one across the near plane is clipped. The rest go to their own strip buffer (`sv`, cap `GV_SKY_VERTS` 256, `GV_SKY_STRIPS` 64), so the sky never takes room from the level's.
- **Draw (`gr_draw`):** in the opaque list after the level, flat strips under the level's colour header, textured strips under the sky header. The level is nearer, so depth hides the sky wherever a wall or roof stands.
- **KOS path:** `fs_open` / `fs_read`, `pvr_mem_malloc`, `pvr_txr_load`, `pvr_poly_cxt_txr` / `pvr_poly_compile`, `pvr_prim`, direct render (`pvr_dr_target` / `pvr_dr_commit`), `pvr_set_bg_color`.
- **Builds without the sound side:** the open-top room comes from the sound build's rooms (`al_out_room`), so a build without it draws no sky.

| Item | Value | Status |
|---|---|---|
| Sky strips a frame, yard views | worst 201 vertices, 53 strips over a sweep of 576 views (6 spots, 16 headings, 6 pitches); 104 to 148 in four sample views | MEASURED (host) |
| TA a frame | at most 201 x 32 B + 2 headers = 6,496 B; 3.4 to 4.8 KB in the sample views | MEASURED (host) |
| Main RAM | mesh 10,720 B (heap) + strip buffer 6,348 B (bss) + code 2,668 B | MEASURED (sh-elf-size, KOS build) |
| Video memory | 8,192 B | FACT |
| CPU | 132 quads and 40 stars through the view matrix a frame while the yard is in view | FACT (code); time OPEN until a boot |

**Sky light:** the yard's floor and walls take a faint cool light from the open sky, baked into the level's vertex light (`sky` in `tools/level_lights.cfg`, 0.07 0.09 0.18, the horizon band's hue; see [occlusion](game-ao.md)). Strongest in the middle of the floor, less into the corners and under the walls; rooms without a view of the sky do not change. Cost at run time: 0.

## The parts

| Part | Built as | Numbers |
|---|---|---|
| Sky | 3 flat bands, lighter toward the horizon, with a 3 degree blended border between bands | (16,20,41) up to 12.5 degrees, (8,16,33) from 15.5 to 30.5 degrees, (8,12,24) above 33.5 degrees; rings at 110 m |
| Stars | 40 small triangles in the top of the dome only (above 38 degrees), five loose groups and a few strays | side 0.27 m at 100 m, about 1 pixel; 5 at 40 % brightness, the rest 16-28 % |
| Near towers | upright rectangles facing the yard, with gaps; some carry a step, a water tank or an antenna | 42, 50 or 58 m away; tops 16 to 46 degrees above the eye; tone (8,8,8) |
| Windows | the 64 x 64 texture on the near towers, point sampled | tungsten lamp colour (255,200,140) at 22, 30 and 58 %, each snapped to RGB565: (57,44,33), (74,60,41), (148,117,82); lit texels 165 dim, 109 mid, 12 bright of 4,096 |
| Far ring | a closed ring of plain rectangles behind the towers, no windows | 90 m away, tone (8,12,16) |
| Own building | 3 dark quads where the level's tall rooms would be seen over the yard wall | z 4 to 8 m, tone (8,8,8) |

## Cost

| Item | Value | Status |
|---|---|---|
| Texture memory | 8,192 B (one 64 x 64 RGB565 texture, no mip levels) | FACT (format size) |
| TA vertex data, yard in view | 648 vertices x 32 B = 20,736 B as loose quads and triangles, plus 2 polygon headers (64 B); about 3.8 KB less if the sky rings are sent as strips | MEASURED (count of the generator's output) |
| Fill | every polygon is opaque | FACT |
| Work per frame | none beyond drawing it; no animation | FACT |
| Sound memory | 0 | FACT |
| Level geometry given back | the yard's former ceiling: 181 triangles, 523 face-corner vertices (export v4 to v5) | MEASURED (the two exports) |

Lit windows on screen in host renders of the generator's output: about 77 in the view from the yard's south end, about 107 from the opening, 17 from the corridor 7 m before the opening. Those counts are from the earlier, denser tile (496 lit texels; the tile now has 286). Brightest window (148,117,82): no channel clips.

## Why it is built this way

- **Flat bands on the RGB565 grid.** Each band colour is exactly representable in RGB565, so a band is one flat colour and the frame buffer's dither has nothing to do there. A smooth dark gradient would show as a few wide steps with a dither pattern crawling over the whole sky. Only the 3 degree borders blend, so the dither is confined to two thin strips.
- **The top band is the background colour.** The level is closed everywhere else, so the background is only ever seen above the yard. That removes the dome's cap: no vertices for the largest part of the sky.
- **Windows as point-sampled texels.** A texel is a whole window bay and is always drawn many pixels wide (about 10 to 14 at these distances). Point sampling turns each lit texel into a crisp rectangle; two lit texels side by side read as a strip window. The texture is never minified, so it needs no mip levels and does not shimmer when the view turns. Odd rows are always dark: they are the floor slabs, so windows never touch vertically.
- **One texture, many towers.** The texture has three column zones: nearly dark, normal, well lit. Each tower takes a zone and an offset. Towers with a top at 34 degrees or more use the well-lit zone, so a tall tower seen as a sliver over a wall top still shows windows and reads as a building, not as a black block in the sky. One in four of the rest uses the dark zone. No two towers show the same face.
- **Tower sizes are whole bays and whole floors.** Widths are multiples of 1.2 m and tops are multiples of 2.8 m, so no window is cut by a tower's edge.
- **Towers are tall.** The yard's walls are up to 4 m high. From the far end of the yard a wall top sits 12 to 14 degrees above the eye, so anything lower is hidden. Tower tops start at 16 degrees.
- **Two rings at different distances.** Walking across the yard shifts the near towers against the far ring: depth from parallax, with no work at run time.
- **No fog.** Distance is carried by tone alone: the far ring is one step lighter than the towers. The PVR fog table is not used, so no indoor polygon changes.
- **Everything opaque.** The PVR resolves visibility per tile before it textures a pixel, so the sky behind the yard's walls costs no texture work, and nothing here needs the translucent list.
- **Quads for the level's own tall rooms.** The level mesh has inner faces only. From the yard's south end the hall (8 m high) would rise above the 4 m wall; without a cover the sky would show through where the building stands.

## Limits

- Stars are about one pixel. A triangle that small can miss a pixel centre for a frame while the view turns.
- The band borders follow rings centred on the yard, so seen from below they curve like a horizon line.
- The backdrop is placed for an eye inside the yard or in the corridor that leads to it. It has no back faces and is not meant to be seen from anywhere else.
- The farthest vertex is 110 m from the yard's middle. The view's far limit must reach it.

## Claims

| Claim | Status | Evidence | Source |
|---|---|---|---|
| Two runs of the generator give the same bytes | MEASURED | md5 equal for both files over two host runs | tools/level_sky.py |
| 648 vertices, 110 flat quads, 22 textured quads, 40 triangles | MEASURED | the generator's own count line | tools/level_sky.py |
| Point-sampled windows stay crisp and do not shimmer when the view turns | OPEN | settles with a capture of the yard while turning | - |
| The band colours show no dither pattern | ESTIMATE | colours chosen on the RGB565 grid; settles with a capture of the sky | - |
| One-pixel stars hold steady while the view turns | OPEN | settles with the same capture | - |
