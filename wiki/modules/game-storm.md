---
title: Storm over the yard (game_storm)
tags: [module, walk-demo, sh4, graphics, audio, lighting]
updated: 2026-12-04
sources: [src/demo/walk/game_storm.c/.h; src/demo/walk/game_app.c; src/demo/walk/game_view.c/.h; src/demo/walk/walk_audio.c]
---
# Storm over the yard (game_storm)

**What you will learn:** how the walk demo's lightning is timed and placed, how its thunder reaches the audio thread, what the sky flash does to the view, what it costs, and what a boot still has to show.
**For:** anyone changing the storm, the yard, or the flash look.

The storm belongs to the open-top room, the yard (`al_out_room`, from the audio build's room tables). A build without audio has no yard room named, so it has no storm. Each frame `game_app.c` calls `gs_tick`; on a strike it posts the thunder, then `gs_sky` gives that frame's flash level to `gv_build`.

## Strikes

| Item | Value | Status |
|---|---|---|
| Time between strikes | 20 to 45 s (`GS_GAP_MIN_MS`, `GS_GAP_MAX_MS`), even spread | FACT (code) |
| Strike point | a ring 150 to 800 m from the yard centre (`GS_RING_MIN_M`, `GS_RING_MAX_M`), any direction; the yard centre is the middle of its plan rectangle | FACT (code) |
| Random numbers | a linear congruential step on a seed: the same seed (`STORM_SEED` in `game_app.c`) and start time give the same storm | FACT (code) |
| Thunder | one `AL_EV_ONESHOT` `WALK_SND_THUNDER` event at the strike point, posted the frame of the strike; the audio thread delays it by distance at 343 m/s, see [Outdoor beds of the yard](walk-outdoor.md#thunder) | FACT (code) |

## Sky flash

- **Level:** three frames, 1.0, 0.3, 0.6 (`gs_flicker`): a stroke, a dip, a weaker second stroke, so it fades rather than repeats. Off between strikes. The full stroke is the strike's own frame, with no ramp up: `gs_tick` starts the flash and `gs_sky` reads frame 1 in the same pass of the game loop, before `gv_build`.
- **Where:** the yard whole; rooms joined to it by an open edge (`lv_edge` open) at `GV_SKY_NEAR` (0.2). Other rooms get none.
- **How:** each vertex colour channel is scaled, not added to: x (1 + `GV_SKY_GAIN` x level x share x tint). Scaling keeps dark joints, patches and props dark under the flash. Share: 1 on a floor, `GV_SKY_WALL` (0.5, half the floor's lift) on an upright face, in between by the face normal's z.
- **Tint:** a cool grey-white (0.94, 0.96, 1.0), no warm part.
- **Cap:** the flash lifts no channel past `GV_SKY_CAP` (217, 0.85 of full scale), the same ceiling as the highlight rule, so the tile and its grout stay readable; a channel already above it is left as it is.
- **Gain:** `GV_SKY_GAIN` 0.6, one constant (0.5 is the step down if the flash reads too strong on a TV). On the host stills (yard, peak frame) the floor patch goes from mean 44 % to 70 % of full scale, 95 % of it under 80 %, brightest channel 212 (83 %, under the 85 % cap), none at 255. At gain 0.4: mean 61 %, 95 % under 70 %, brightest 187 (73 %).
- **565 near the cap:** cut to 5-6-5 without dither, the yard floor patch at the peak frame keeps the same run lengths as with no flash (green runs mean 8.0 px at gain 0.6 against 9.4 px, max 54 px both): no new band edge from the cap.
- **Switch:** `GS_FLASH` in `game_storm.h`, 0 by default. At 0 the strikes and the thunder run and `gs_sky` returns 0, so the view is the same as without the storm. The flash is a new look and stays off until it has been seen and approved.
- **Photosensitive safety:** ITU-R BT.1702 and WCAG 2.3.1 (three flashes or below threshold): at most 3 flashes in any one second. A strike is two strokes in three frames (50 ms), strikes come at least 20 s apart, so the most in any second is 2.

## Cost

| Item | Value | Status |
|---|---|---|
| ELF text | +1,028 B: game_storm.o 328, game_view.o +412 (the sky), game_app.o +268, alignment +20 | MEASURED (sh-elf-size, KOS build) |
| RAM | storm state 20 B on the main thread's stack; no static RAM | FACT (code) |
| VRAM, TA | 0: the flash changes vertex colours only, no new vertex | FACT (code) |
| CPU | a strike test a frame; with the flash on, one pass over the open edges and three scale-and-clamp steps a vertex of the lit rooms for three frames | FACT (code) |
| Sound RAM | the thunder clip, counted in [Outdoor beds of the yard](walk-outdoor.md) | FACT |

## Open

| Check | What to look for | Status |
|---|---|---|
| Thunder in the yard | first roll 20 to 45 s after start, then one a gap; delay grows with the strike's distance (up to 2.3 s at 800 m) | OPEN until a boot |
| Flash look | host stills of the three flash frames in the yard, then a look on hardware with `GS_FLASH` 1 | OPEN |
| Sky bands on the peak frame | the drawn sky lifting one step with the flash is not coded; the host stills draw no sky | OPEN |

## See also

- [Outdoor beds of the yard](walk-outdoor.md)
- [Walk audio](walk-audio.md)
- [Normal map](game-nmap.md)
