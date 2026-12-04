---
title: Physics sound events (al_phys)
tags: [module, sh4, physics]
updated: 2026-12-04
sources: [src/core/al_phys.h, src/core/al_phys.c, src/core/al_mbox.h, tools/al_phys_check.c]
---
# Physics sound events (al_phys)

**What you will learn:** how a physics impact, blast or roll becomes a sound event in the mailbox; the frame swap, the strength byte, the material map, the limits, the cost.
**For:** whoever writes the Kosmos wrapper that reads the physics library's events and calls these three posts, and whoever wires their sounds in a demo.

`al_phys` is the producer side only. It takes plain floats and ints in the physics library's frame (`include/kat4_world.h` of KATAM4RI 3f3f6b6 (other team's clone, not in this repository's pin 77b2494): metres, +y up), turns them into `al_event_t` in the audio frame (+z up) and posts them with `al_mbox_post`. It does not include the physics headers: the wrapper reads the library's events (`kat4_event_impact`, `kat4_event_blast`, `kat4_event_roll_start`, `kat4_event_roll_end`, or the world callback) and calls these. No demo calls it yet, and no consumer plays the roll event yet.

## Interface

| Call | Inputs (unit) | Posts | Returns |
|---|---|---|---|
| `al_phys_init(p, tag)` | `tag`: `AL_PHYS_MAT_N` surface tags, one a material (the level's `LV_TAG_*`) | nothing; clears the limits | |
| `al_phys_impact(p, body, x, y, z, strength_ns, material, contact, now_ms)` | body slot; hit point m; strength N·s; material `AL_PHYS_MAT_*`; contact 1 = a body hit, 0 = a shot (Apply Impact); producer ms | `AL_EV_IMPACT`: arg = `tag[material]`, id = variant + strength byte x 256, pos = the point | 1 posted, 0 filtered or ring full |
| `al_phys_blast(x, y, z, strength_ns, now_ms)` | centre m; strength N·s | `AL_EV_ONESHOT`: id = `AL_PHYS_BLAST_SND`, arg = strength byte, pos = the centre | 1 posted, 0 ring full |
| `al_phys_roll(p, body, x, y, z, speed_ms, now_ms)` | body slot 0..63 (outside: ignored); centre m; speed m/s, 0 = the roll ended | `AL_EV_ROLL`: id = body, arg = speed in 0.05 m/s units (0 = end), pos = the centre | 1 posted, 0 held back or ring full |
| `al_phys_strength_byte(strength_ns)` | N·s | nothing (pure) | 0 under 0.5 N·s, else 1..255 |
| `al_phys_trim(byte, ref)` | two strength bytes | nothing (pure) | TL units to add to a sound's level: (ref - byte) x 45 / 128; 0 when byte is 0 |
| `al_phys_yaw(heading_rad)` | the library's heading, rad | nothing (pure) | the mailbox yaw, rad: -heading |
| `AL_PHYS_BLAST_SND` | 0 | the one-shot id of the blast; the walk demo's `WALK_SND_BLAST` is the same id (host check) | |
| `AL_PHYS_ID_CONTACT`, `AL_PHYS_ID_SHOT` | 0, 1 | the impact id's low byte; 1 is the walk demo's ricochet `PING_ID` | |

The state `al_phys_t` belongs to the caller: one per world, on the producer thread only.

The parameter lists and limits differ from the node spec's in four places, on purpose:
- The impact takes the body (the rate limit is per body) and no normal: no event field carries a normal, and the sound does not use it.
- The blast takes no radius: one blast sound, no field for it.
- Every call takes the producer's ms clock (`al_event_t.t_ms`), so the check runs on the host with no clock.
- The floor for a body hit is 1.0 N·s (`AL_PHYS_HIT_MIN_NS`), not the library's 0.5 N·s: a contact impact between 0.5 and 1.0 N·s never posts. Shots have no floor beyond the byte's 0.5 N·s.

Wiring: a reader of `AL_EV_IMPACT` must compare the variant as `id & 0xFF` and read the strength as `id >> 8`. walk_audio.c today compares the whole id against `PING_ID`, which holds only while every poster leaves the strength byte 0; wire it before the first physics impact reaches it.

## Frames

| Item | Physics library | Mailbox (audio) | al_phys does |
|---|---|---|---|
| Position | metres, +y up; SH4DER-PVR's world: x east, z north | metres, x right (east), y forward (north), z up | (x, y, z) -> (x, z, y) |
| Heading or yaw | heading 0 = +z (north), positive toward +x (clockwise seen from above) | yaw 0 = facing +y (north), counter-clockwise about +z positive | yaw = -heading (`al_phys_yaw`) |
| Strength | N·s | one byte, log (below) | `al_phys_strength_byte` |
| Speed | m/s | 0.05 m/s units, 1..255 (0.05..12.75 m/s; faster holds at 255) | x 20, rounded, held to 1..255 |

## The strength byte

byte = round(255 x log2(J / 0.5) / log2(1000 / 0.5)) = round(23.254 x log2(J / 0.5)), held to 1..255; under 0.5 N·s it is 0, which means "not given". The range 0.5 to 1000 N·s is the one the physics spec states for On Physics Impact; above 1000 N·s the byte stays 255. A step is 3.03 % of strength, about 23 steps an octave.

| Part | Rule | Status |
|---|---|---|
| Log | `shz_log2f` (SH4ZAM; Kosmaths has no log) reads the float's bits: for x = 2^e (1 + m), 0 <= m < 1, it returns e + m + 0.0573, against the exact e + log2(1 + m). The error m + 0.0573 - log2(1 + m) runs from -0.029 octave (m = 0.443) to +0.057 (m = 0): -0.67 to +1.33 byte steps; with the two roundings, at most 2 steps | FACT (derivation from shz_scalar.inl.h) |
| Byte against the exact log2 | at most 2 steps off over 0.5..1000 N·s (15,206 points); the trim at most 1 TL off | MEASURED (host check; `shz_log2f` is the same plain C on host and SH-4, a bit trick on the float's exponent, no FPU instruction of its own) |
| Byte 0 | "not given": an impact or one-shot posted by older code (strength byte 0) keeps its full level | FACT (code) |
| Level from the byte | `al_phys_trim(byte, ref)`: 45 / 128 = 0.35 TL units a step, so amplitude follows about J^0.5 and 0.5 to 1000 N·s spans about 33 dB. A step is linear because the byte is already a log: no table | ESTIMATE (not heard) |
| A shaped level curve | a 256-entry `uint8_t` table, 256 B rodata, only if a listen asks for a knee | PLANNED |

Sample bytes (exact log2): shot 8 N·s -> 93; debris 0.5..4 N·s -> 1..70; drum knock 50..120 N·s -> 154..184; blast 600 N·s -> 238.

## Limits on impacts

| Limit | Value | Where |
|---|---|---|
| A contact impact under 1 N·s | not posted (silent) | `AL_PHYS_HIT_MIN_NS` |
| One body's contact impacts | at most one per 100 ms; the rest are not posted | `AL_PHYS_HIT_GAP_MS`, per body slot 0..63 (`AL_PHYS_BODIES`) |
| Shots (contact 0) | always posted, and they start the body's 100 ms | |
| A body slot outside 0..63 | posted with no per-body limit | |
| Speed change | the physics library raises a contact impact only when the normal impulse is at least 0.5 N·s (`KAT4_IMPACT_MIN`, kat4_world.h:91; kat4_contact.h:498) and changed the body's speed by at least 0.5 m/s (`KAT4_BOUNCE_MIN`, kat4_world.h:82; kat4_contact.h:499 and 504, pn x inv_mass), then at most one a pair every 6 steps (`KAT4_IMPACT_GAP`, kat4_world.h:93). Source: KATAM4RI 3f3f6b6 (other team's clone, not in this repository's pin 77b2494); the gate is unverified from this repository | the library |
| The mailbox | 32 events (`AL_MBOX_EVENTS`); a full ring drops the newest and counts it | al_mbox |

A burst at its worst: a blast and six pieces of debris landing in one step post 7 events and take 7 of the pool's 12 sounds; a second wave steals the steps first, then the oldest (al_pool).

## Material map

| Physics material (`AL_PHYS_MAT_*`, the library's `KAT4_MAT_*` numbers) | Surface tag (walk demo) |
|---|---|
| METAL 0 | METAL |
| WOOD 1 | WOOD |
| STONE 2 | CONCRETE |
| DIRT 3 | CARPET |
| FLESH 4 | CARPET |
| GLASS 5 | TILE |
| RUBBER 6 | CARPET |
| outside 0..6 | as STONE (the library's own fallback) |

The table is the caller's (`al_phys_init`): the core does not know a level's tags. The walk demo's table is the one above; the host check builds it from `LV_TAG_*`. The walk demo's impact sound splits metal from not metal only.

## Rolling

One body rolls at a time: the first that starts holds the roll until it ends; another body's roll calls are ignored meanwhile. A roll posts on start and on end at once, and while rolling at most one update each 66 ms (`AL_PHYS_ROLL_GAP_MS`, four 60 Hz frames), so a roll costs at most 15 events a second. The wrapper must call `al_phys_roll(..., 0, ...)` on the library's roll end and when the body is destroyed, or the roll is held.

The sound for it (design change, no original): the resident wind clip on one positional loop voice pair, pitched by speed, low-passed (FLV). 2 voices, 0 KiB sound RAM. PLANNED: the loop voice is not built; nothing plays `AL_EV_ROLL` yet.

## Cost

| Item | Value | Status |
|---|---|---|
| Sound RAM, VRAM, DSP | 0 | FACT |
| Voices | 0 now; the roll voice pair 2 when built (pool 24 + beds 7 + 2 = 33 of 64) | FACT (count) |
| `al_phys_t` | 276 B on the SH-4 (280 B on a 64-bit host), the caller's: 64 x 4 B times, 8 B bitmask, tag pointer, roll body and time | MEASURED (sizeof, sh-elf-gcc and host) |
| Text | 956 B (al_phys.o; init 52, strength byte 108, trim 44, impact 364, blast 144, roll 244); rodata 0, bss 0 | MEASURED (sh-elf-size, 2026-12-04) |
| CPU | one `shz_log2f` an impact or blast; a few compares | ESTIMATE |

KOS path: none of its own; `al_mbox_post` (KOS semaphore signal) per event.

## Related

- [Walk demo audio thread](walk-audio.md)
- [Voice pool](al-pool.md)
- [Wind gust schedule](walk-gust.md)
- The physics library's spec: KATAM4RI `wiki/library/physics-nodes.md`
