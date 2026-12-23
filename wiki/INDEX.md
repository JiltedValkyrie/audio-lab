---
title: Index
tags: [index]
updated: 2026-12-03
sources: [every page's front matter]
---
# Index

**What you will learn:** every page in one line, for search and for automated readers.
**For:** automated readers, and anyone looking for a page by name or tag.

Public wording for this area is "3D positional audio" and "room effects". Product names appear here only as factual citations, on the research pages that cite them.

Format: `path | title | tags | updated | summary`. `llms.txt` is the short guide for automated readers.

## top level

- [README.md](README.md) | Audio wiki | start | 2026-12-03 | what this wiki holds, how to read a page, and where to start.
- [STRUCTURE.md](STRUCTURE.md) | Wiki structure | meta | 2026-12-03 | the tree, the ledger row, the status legend, the rules.
- [glossary.md](glossary.md) | Glossary | glossary | 2026-12-03 | the terms on these pages.
- [open-questions.md](open-questions.md) | Open questions | open | 2026-12-03 | every open item, with the test that would settle it.
- [llms.txt](llms.txt) | llms.txt | index | 2026-12-03 | the short guide for automated readers.

## start-here

- [start-here/what-it-is.md](start-here/what-it-is.md) | What it is | start | 2026-12-03 | the chip, the plan and what this wiki covers.
- [start-here/where-to-start.md](start-here/where-to-start.md) | Where to start | start | 2026-12-03 | the reading order, and how to add a fact.

## hardware

- [hardware/ledger-aica.md](hardware/ledger-aica.md) | Ledger: AICA sound chip, its DSP and its ARM7 | hardware, ledger, aica, dsp, arm7 | 2026-12-03 | one row per fact: clocks, sound RAM, DSP, pan and level, filter, Pro Logic II, budgets, ARM7. IDs AICA-001 to AICA-111.
- [hardware/ledger-vram.md](hardware/ledger-vram.md) | Ledger: video memory (VRAM) of the walk demo | hardware, ledger, pvr, vram, walk-demo | 2026-12-04 | the PVR buffers, the textures, what is left, the 1,024 KB reserve.

## methods

- [methods/host-test-first.md](methods/host-test-first.md) | Host test first | method, test | 2026-12-03 | what a host check shows and does not show.
- [methods/maths-rule.md](methods/maths-rule.md) | The maths rule | method, maths | 2026-12-03 | which library gives each maths routine, and when hand-written maths is allowed.
- [methods/dsp-probe-safety.md](methods/dsp-probe-safety.md) | DSP probe safety | method, dsp, test | 2026-12-03 | the conditions a DSP probe must meet before its result counts.
- [methods/address-offsets.md](methods/address-offsets.md) | Address offsets | method, address | 2026-12-03 | store offsets only; the SH-4 and ARM bases.
- [methods/benchmarking.md](methods/benchmarking.md) | Benchmarking | method, benchmark | 2026-12-03 | one line a number; never mix MEASURED and ESTIMATE.

## modules

- [modules/aica-reg.md](modules/aica-reg.md) | AICA register layer (aica_reg) | module, aica, sh4, dsp | 2026-12-04 | direct G2 register access beside KOS: one-write key on and off, voice words, DSP table load; hazards and what is unchecked
- [modules/al-bed.md](modules/al-bed.md) | Ambient beds (al_bed) | module, aica, sh4 | 2026-12-04 | looping ambient beds: load, slew, placement, voice setup, cost
- [modules/al-dsp.md](modules/al-dsp.md) | DSP engine (al_dsp) | module, aica, dsp, sh4 | 2026-12-04 | boot ring probe (placement, TABLE = 1 base, base unit, length), table load, sliced ring clear, output gate, cost
- [modules/al-rooms.md](modules/al-rooms.md) | Room tables of the walk demo (al_rooms) | module, aica, dsp, walk-demo | 2026-12-04 | reverb preset a room, delay class, azimuth pan table, bed a room, cost
- [modules/al-pool.md](modules/al-pool.md) | Voice pool (al_pool) | module, aica, sh4 | 2026-12-04 | positional one-shots: two voices a sound, start, steal, distance loss, reverb feed, cost
- [pl2-matrix.md](pl2-matrix.md) | Pro Logic II-Compatible Matrix Surround (`src/effects/al_pl2.h`) | effects, aica, dsp, surround | 2026-12-22 | 5.0-to-2.0 matrix surround encoder using a 3-stage Hilbert all-pass pair and asymmetric `0.866 / 0.5` fold.
- [binaural-headphones.md](binaural-headphones.md) | 3-Mode Spatial Audio & Headphone Binaural (`src/effects/al_binaural.h`) | effects, aica, binaural, headphones | 2026-12-22 | stereo, PLII receiver, and Woodworth ITD/ILD/LPF headphone binaural cues with rear pinna darkening and wet boost.
- [env-presets.md](env-presets.md) | Acoustic environment presets (`src/effects/al_env_preset.h`) | effects, aica, dsp, reverb | 2026-12-22 | five room reverb classes with selective outdoor send gating.
- [bus-ducking.md](bus-ducking.md) | Priority bus ducking and attenuation (`src/attenuation/al_duck.h`) | attenuation, ducking, underwater, tinnitus | 2026-12-22 | 6-level priority bus ducking, underwater muffle, blast-deafness recovery, and directional mic beam shaping.
- [modules/al-phys.md](modules/al-phys.md) | Physics sound events (al_phys) | module, sh4, physics | 2026-12-04 | physics impacts, blasts and rolls into mailbox events: frame swap, log strength byte, material map, limits, cost
- [modules/al-shadow.md](modules/al-shadow.md) | Shadow registers (al_shadow) | module, aica, sh4 | 2026-12-04 | per-voice AICA words kept in SH-4 RAM, dirty-word flush in batches of 8, cost
- [modules/audio-wake.md](modules/audio-wake.md) | Audio thread wake (al_mbox_wait) | module, aica, sh4, threads | 2026-12-04 | what wakes the audio thread instead of a 1 ms sleep, its deadlines, cost and latency.
- [modules/game-ao.md](modules/game-ao.md) | Level occlusion baked at start (game_ao) | module, walk-demo, sh4, graphics, lighting, tool | 2026-12-04 | how the level's corner darkening is baked at start on the SH-4 from build-time boxes and light parts; cost, error against the PC bake, reasons.
- [modules/game-app.md](modules/game-app.md) | Walk demo game loop (game_app) | module, walk-demo, sh4, input | 2026-12-04 | frame order, start-up, pad layout, events, serial prints.
- [modules/game-barrel.md](modules/game-barrel.md) | Exploding barrels (game_barrel) | module, walk-demo, sh4, pvr, graphics, gameplay, audio | 2026-12-04 | Four barrels: shot test, blast, chain, light slot, collision; body, fire and multiply scorch draws and order; build switch, cost.
- [modules/game-wetwall.md](modules/game-wetwall.md) | Wet wall over the flood (game_wetwall) | module, walk-demo, sh4, pvr, graphics | 2026-12-04 | Simple wet wall: flood walls from the level, load-time darkening in lv_col, one scrolling droplet pass, kept and left-out spec pins, no mips, draw order, build switch, cost.
- [modules/game-echo.md](modules/game-echo.md) | Echo rings overlay (game_echo) | module, walk-demo, sh4, pvr, graphics, audio, diagnostic | 2026-12-04 | L-trigger diagnostic: rings at the first echo path lengths round the last sound (a travel-time diagram), wall ticks, cost.
- [modules/game-torch.md](modules/game-torch.md) | Hand torch (game_torch) | module, walk-demo, sh4, pvr, graphics, lighting | 2026-12-04 | D-pad up torch: near add on the level colours, screen carve and boost from SH4DER-PVR, numbers, draw order, build switch, cost.
- [modules/game-flick.md](modules/game-flick.md) | Flickering corridor lamp (game_flick) | module, walk-demo, sh4, graphics, lighting, tool | 2026-12-04 | one lamp dips in short bursts (off by default): its light share from two bakes, exact colour return, the ceiling fixture, cost, flash safety.
- [modules/game-nmap.md](modules/game-nmap.md) | Muzzle-flash relief on walls, floors and small tiles (game_nmap) | module, walk-demo, sh4, pvr, graphics, lighting | 2026-12-04 | how the wall panels get relief from the flash: map axes, half vector per corner, cap, cost.
- [modules/game-render.md](modules/game-render.md) | Level drawing on the PVR (game_render) | module, walk-demo, pvr, graphics | 2026-12-04 | headers, tiles, relief maps, list order (autosort off), VRAM and TA cost, KOS path.
- [modules/game-puddles.md](modules/game-puddles.md) | Puddles in the yard (wet patches, water tag) | module, walk-demo, sh4, graphics, audio, tool | 2026-12-04 | where the puddle shapes come from, the patch over the floor, the wet tone, soft rim and water step, the reflection (mirror pass and layer), depth check, cost.
- [modules/game-view.md](modules/game-view.md) | First-person view build (game_view) | module, walk-demo, sh4, graphics | 2026-12-04 | projection, near and side planes, portal rectangles, room skip, muzzle light, sky flash, cells, caps.
- [modules/game-storm.md](modules/game-storm.md) | Storm over the yard (game_storm) | module, walk-demo, sh4, graphics, audio, lighting | 2026-12-04 | lightning timing and strike points, the thunder event, the sky flash (off by default), cost and boot checks.
- [modules/game-move.md](modules/game-move.md) | Movement and collision (game_move) | module, walk-demo, sh4 | 2026-12-04 | walk, turn, collision, footstep, room and floor tag, rays, cost.
- [modules/game-gun.md](modules/game-gun.md) | Pistol and shot (game_gun) | module, walk-demo, sh4, graphics | 2026-12-04 | what the pistol module owns, its call order, its numbers and why world_to_cam is written by hand.
- [modules/knock.md](modules/knock.md) | The Knock demo (knock, knock_screen, knock_data) | module, knock-demo, aica, dsp, sh4, pvr | 2026-12-04 | cue table and engine action fields, room presets, the screen's states, meters, blind and spike modes, screen cost, the preview app.
- [modules/level-sky.md](modules/level-sky.md) | Night sky and skyline of the yard (level_sky) | module, walk-demo, graphics, pvr, tool | 2026-12-04 | the yard's static night backdrop: parts, file format, PVR cost and the reason for each choice.
- [modules/level-data.md](modules/level-data.md) | Level tables (level_data) | module, walk-demo, level, tools | 2026-12-04 | baked level tables, enum check by the bake, record sizes.
- [modules/level-tiles.md](modules/level-tiles.md) | Level detail tiles and the per-panel wall detail (level_tiles) | module, walk-demo, graphics, pvr, tool | 2026-12-04 | the eight generated tiles, how wear and repairs are placed a panel at a time with no repeat, cost and reasons.
- [modules/main.md](modules/main.md) | Disc streaming check (main) | module, app, sh4, streaming, aica | 2026-12-04 | the default program: a VQ still and a looping ADPCM stream fed from a RAM read-ahead ring; call order, KOS path, costs.
- [modules/t0-lock.md](modules/t0-lock.md) | Lock null test (t0_lock) | module, app, aica, test | 2026-12-04 | the retired by-ear test whether two voices key on in the same sample: phases, residual numbers, voice setup, cost.
- [modules/walk-audio.md](modules/walk-audio.md) | Walk demo audio thread (walk_audio) | module, walk-demo, aica, dsp, sh4 | 2026-12-04 | what each event plays, the clips and their fallbacks, levels, reverb and beds by position, the thread loop, cost.
- [modules/walk-bed.md](modules/walk-bed.md) | Room beds and reverb by position (walk_bed) | module, walk-demo, aica, dsp, sh4 | 2026-12-04 | equal-power bed blend across an opening's band, reverb weights of every opening in reach, class swap margin, COEF and send mix, cost.
- [modules/walk-outdoor.md](modules/walk-outdoor.md) | Outdoor beds of the yard (walk_out_eval, al_bed_share) | module, walk-demo, aica, sh4, tool | 2026-12-04 | wind and rain of the open-top yard inside it and through its openings: area-source law, tables, numbers, cost.
- [modules/walk-gust.md](modules/walk-gust.md) | Wind gust schedule (al_sched, walk_gust) | module, walk-demo, aica, sh4, tool | 2026-12-04 | one baked gust table for the yard's wind and rain sound and the weather picture: interface, layout, loop, reads ahead, limits, cost.
- [modules/tuning-decisions.md](modules/tuning-decisions.md) | Tuning decisions behind code constants | module, tuning, provenance | 2026-12-04 | where each hand-set value came from (look test, listening test, mock, review), with dates.

## research

- [research/README.md](research/README.md) | Research notes | research, index | 2026-12-03 | what each research note covers and what it settled.
- [research/prologic2-plan.md](research/prologic2-plan.md) | The Pro Logic II and room-effects plan | research, plan | 2026-12-03 | the encode, the DSP budgets, presets, rear levels, risks.
- [research/the-knock.md](research/the-knock.md) | The Knock: the room demo script | research, demo | 2026-12-03 | the 90-second script, beat by beat, with the hardware each beat asks for.
- [research/decoder-options.md](research/decoder-options.md) | Decoder and listening paths | research, decoder | 2026-12-03 | what the listening paths can show; the decoder options and their open points.
- [research/concept-v2.md](research/concept-v2.md) | Concept v2: making the rear turn legible | research, demo, listening, cues | 2026-12-03 | rear cues without a decoder, staged turns, the first 3 seconds, and the CC0 pack fit.
- [research/reference-title-sound.md](research/reference-title-sound.md) | Reference: what a 2001 action title did with sound | research, reference, audio, eax, music | 2026-12-03 | gunfire, bullet time, slow motion, music, and the open EAX and room questions.
- [research/release-needs.md](research/release-needs.md) | What a release version needs | research, release, licence, trademark | 2026-12-03 | the notices already in place, own sounds, CC0 packs, the name restriction, and open items.
- [research/walkable-v3-questions.md](research/walkable-v3-questions.md) | Walkable version: questions for the engine work | research, demo, v3, questions | 2026-12-03 | ring per room, live pan and occlusion, ARM7 work, latency and budgets, as questions.
- [research/room-acoustics-sources.md](research/room-acoustics-sources.md) | Room acoustics sources: absorption coefficients, air absorption, Sabine and Eyring | research, room-acoustics, absorption, reverb, sources | 2026-12-03 | absorption rows at 125 Hz, 500 Hz and 4 kHz with their library entries; air absorption; the Sabine and Eyring forms; critical distance; closet guidance.
- [research/dsp-spatial-libraries.md](research/dsp-spatial-libraries.md) | DSP spatial-audio libraries for a node graph | research, dsp, licence, node-graph | 2026-12-03 | how a KOSMOS node is built and run; candidate libraries with their licences; the first node set.
- [research/sfx-sources.md](research/sfx-sources.md) | Sound sources for the demo: OpenGameArt candidates | research, sfx, licence, sources | 2026-12-03 | gunshot, door, wood and footstep candidates with licences from search snippets; the gunshot beat idea.
- [research/reference-clip-analysis.md](research/reference-clip-analysis.md) | Reference clip analysis: numbers from the comparison capture | research, reference, measurement, eax, rt60 | 2026-12-03 | the measurement list, the comparison targets and the reading rules; OPEN until the numbers arrive.
- [research/eaxefx.md](research/eaxefx.md) | EAX reverb on OpenAL EFX: a reference (eaxefx) | research, reference, eax, efx, reverb, licence | 2026-12-03 | the EAX-to-EFX reverb mapping with line citations, the preset values, the RT60 comparison and the licence terms.

## errata

- [errata/README.md](errata/README.md) | Errata | errata | 2026-12-03 | where sources disagree, and the rule we follow for each.

## status

- [status/maturity.md](status/maturity.md) | Maturity: how far along each part is | status | 2026-12-03 | each part's label, its evidence, and what would move it up.
