---
title: Walk demo game loop (game_app)
tags: [module, walk-demo, sh4, input]
updated: 2026-12-04
sources: [src/demo/walk/game_app.c]
---
# Walk demo game loop (game_app)

**What you will learn:** the order of one frame in the walk demo, the pad layout, the start-up steps and what the loop prints.
**For:** anyone changing controls, the spawn, the frame order or the serial prints.

One frame: pad -> movement and collision ([game_move](game-move.md)) -> room id and visibility -> al_mbox listener and events for the audio thread (single producer: this thread) -> puddle layer and mirror ([game-puddles](game-puddles.md)) -> view build ([game_view](game-view.md)) -> PVR ([game_render](game-render.md)).

## Start-up

| Step | Rule | Status |
|---|---|---|
| Timer | with GAME_AUDIO, `thd_set_hz(1000)` first: the audio thread needs 1 ms sleeps | FACT (code) |
| PVR | autosort off: the translucent list draws in the order it is sent (the normal map's grey passes, then its picture) | FACT (code) |
| Video | 640 x 480 RGB565 with dithering on: 565 is 5-6 bits a channel and dim walls band without it (KOS sets it with the mode; set again explicitly) | FACT (code) |
| Bake | occlusion and vertex colours once (`gao_bake`), then the flicker lamp steps and fixture (`gfl_init`); each prints its time | FACT (code) |
| Prints | VRAM free at start and main RAM free at load end, each in KB (1000 B) and B | FACT (code) |
| Spawn | x 0, y -19.5 m, yaw 0: corridor S, far end, facing the hall; not checked against the plan view | ESTIMATE |
| Seeds | storm 0x5747, flicker 0x464C: the same seed gives the same strikes and lamp bursts | FACT (code) |

## Pad

| Input | Action | Status |
|---|---|---|
| Y / A | forward / back | FACT (code) |
| X / B | strafe left / right | FACT (code) |
| Stick left / right | turn (left = +yaw, counter-clockwise positive); joyx negative to the left | FACT (code), ASSUMPTION (joyx sign, boot check with joyy) |
| Stick up / down | look; joyy negative up (the same reading the old stick-forward layout used) | FACT (code), ASSUMPTION (joyy sign) |
| D-pad up, press | torch on / off, starts off; built only with GAME_TORCH ([game-torch](game-torch.md)) | FACT (code) |
| D-pad left, press | reload ([game-gun](game-gun.md)); refused when full or running | FACT (code) |
| D-pad down, held | crouch ([game-move](game-move.md)); the D-pad no longer turns or looks (stick only) | FACT (code) |
| R trigger past 128 | fire (on the press) | FACT (code) |
| L trigger past 128 | the echo rings show (diagnostic, [game-echo](game-echo.md)) | FACT (code) |
| START | quit (on the press); with GAME_AUDIO the audio stops (about 120 ms: TL ramp, DSP fade, thread joined) and the spike screen runs until A or START | FACT (code), ESTIMATE (120 ms) |
| Stick dead zone | 15 % of the signed 8-bit range | FACT (code) |

## Events

| Event | When | Status |
|---|---|---|
| STEP | every footstep, tag = floor tag under the feet | FACT (code) |
| FIRE | on the trigger press, at the muzzle; the shot traces from the eye and ricochets off a wall (or floor, ceiling) | FACT (code) |
| IMPACT id 0 | the first hit: a wall (its tag), the floor (the floor tag), a ceiling or other raised face (tag 0); a miss into open sky posts none | FACT (code) |
| IMPACT id 1 | the ping: where the ricochet lands, 60 ms after the first impact (walk_audio.c plays PING.PCM for it) | FACT (code) |
| ONESHOT thunder | on a lightning strike; the audio side delays it by distance (walk_audio.c) | FACT (code) |

## Prints

| Line | Rate | Status |
|---|---|---|
| `GAME:` frame time (smoothed), build time, strips, TA bytes with the pistol and effects, drops, mailbox drops; with L held `ECHO:`; with a puddle in view `MIRROR:` | every 2 s, about 160 B (about 15 ms of serial at 115,200 baud) | ESTIMATE (line length) |
| `NMAP:` normal map label | once a second while a flash is on, 64 lines at most | FACT (code) |
| `GAME: view buffer full` | once | FACT (code) |
| `GAME: room` | on a room change | FACT (code) |
| The style pass of game_app.c (header, docs, braces, one statement and one declaration a line, numbers moved here) changes no byte of any src object | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

KOS path: `pvr_init` (autosort off), `vid_set_mode`, `vid_set_dithering`, `maple_enum_type` / `maple_dev_status`, `timer_us_gettime64`, `thd_set_hz`, `mallinfo` + `mm_sbrk` (RAM free), `pvr_mem_available`.

## Related

- [First-person view build](game-view.md)
- [Level drawing on the PVR](game-render.md)
- [Walk demo audio](walk-audio.md)
- [Pistol and shot](game-gun.md)
