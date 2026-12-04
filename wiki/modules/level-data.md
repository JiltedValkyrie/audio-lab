---
title: Level tables (level_data)
tags: [module, walk-demo, level, tools]
updated: 2026-12-04
sources: [src/demo/walk/level_data.h, tools/level_bake.py, tools/level_tex.py]
---
# Level tables (level_data)

**What you will learn:** what the baked level tables hold, who writes them, which tool checks the enums, and the record sizes.
**For:** anyone changing the level bake, adding a table, a surface tag or a texture.

tools/level_bake.py writes src/demo/walk/level_data.c (GENERATED) from the Blender export. All tables const and read-only but `lv_col` and `lv_flick_d` (RAM); metres, z up.

| Part | Rule | Status |
|---|---|---|
| Enum check | `check_enums` in level_bake.py parses level_data.h by regex: `LV_TAG_*` must follow level_bake.py TAGS order, `LV_TEX_*` = NONE + level_tex.py TILES order + COUNT; the bake fails otherwise. Keep one enum name a line | FACT (code) |
| `LV_PUDDLE_MAX` | 16 corners an outline may have, the same as level_bake.py PUDDLE_MAX | FACT (code) |
| `lv_room_t` | id, bounding box, plan x0, y0, x1, y1, vertex / face / segment ranges | FACT (code) |
| `lv_seg_t` | collision wall, starts below head height | FACT (code) |
| `lv_edge_t` | opening between rooms a and b: floor span (x0, y0)-(x1, y1), height h | FACT (code) |
| `lv_vert_t` | 16 B; u, v texture coordinates 8.8 fixed (256 = one repeat of the face's tile) | FACT (struct size) |
| `lv_vlit_t` | a vertex's light parts 0..255: a = ambient (darkened by the occlusion), l = half the lamp light | FACT (code) |
| `lv_face_t` | 20 B; v relative to the room's first vertex; 3 or 4 vertices (n); tex = LV_TEX_*; d = plane constant | FACT (struct size) |
| `lv_ao_t` | occlusion: on (0 = flat tones), rays a point, reach metres, look (SH4DER_AOLOOK_*) | FACT (code) |
| `lv_col` | RAM vertex colours 0xAARRGGBB, written once by gao_bake (game_ao.c) | FACT (code) |
| `lv_tex_height` | a texture id's height in HEIGHT.BIN, -1 = no relief; `lv_height_count` = heights in HEIGHT.BIN (level_tex.py HEIGHTS) | FACT (code) |
| The style pass of level_data.h (header, one field and one declaration a line, enums unchanged, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

## Related

- [Level tiles](level-tiles.md)
- [Movement and collision](game-move.md)
- [Puddles](game-puddles.md)
