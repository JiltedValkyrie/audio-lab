---
title: Audio thread wake (al_mbox_wait)
tags: [module, aica, sh4, threads]
updated: 2026-12-04
sources: [src/core/al_mbox.c al_mbox_wait, al_mbox_wake; src/core/al_bed.c al_bed_due_ms; src/core/al_pool.c al_pool_due_ms; src/demo/walk/walk_audio.c audio_main; src/demo/knock/knock.c run_acts, due_ms]
---
# Audio thread wake (al_mbox_wait)

**What you will learn:** what wakes the audio thread in the walk demo and the Knock, what it waits for in between, what it costs, and what it does not change.
**For:** anyone changing the audio thread's loop, the mailbox, or the scheduler rate.

The audio thread used to sleep 1 ms (`thd_sleep(1)`) and look at everything on every pass, whether there was work or not. It now blocks on one KOS semaphore and runs only when there is something to do.

## What wakes it

| Source | How | Where |
|---|---|---|
| A sound event (step, shot, impact, one-shot) | `al_mbox_post` signals the semaphore | src/core/al_mbox.c |
| A listener write (every frame of the walk demo) | `al_mbox_set_listener` signals it | src/core/al_mbox.c |
| The Knock's pad loop (mute, gate, encoder, quit) | `al_mbox_wake` once a frame | src/demo/knock/knock.c |
| A stop request | `al_mbox_wake` before `thd_join` | walk_audio.c, knock.c |
| The next deadline | `sem_wait_timed` with the time to it | below |

Deadlines: a bed slew step (1 ms while a bed is away from its target), a shared bed voice's delayed key on, a pool start waiting for the AICA to take its setup (1 ms: the AICA gives no signal), a playing sound's key off; in the Knock, the next script action (a knock 120 ms early to set up its voices), a voice stop and the next spike block. With nothing due the thread waits with no deadline.

After a wake the thread drops the signals that piled up and drains the whole mailbox, so a burst of posts costs one pass.

## Claims

| Claim | Status | Evidence |
|---|---|---|
| Idle passes: from about 1,000 a second to the frame rate (60 a second, the listener write) when no bed slews and no sound starts | ESTIMATE | code reading |
| While walking across an opening the bed slews every frame, so the thread still steps at 1 ms for a few ms after each frame | ESTIMATE | code reading: the target changes with each listener write |
| `sem_signal` alone makes the thread runnable but KOS does not switch to it until the posting thread blocks or the next tick (1 ms at `thd_set_hz(1000)`), so a post and `al_mbox_wake` follow the signal with `thd_pass`: the audio thread runs at once, a context switch away, instead of up to a tick later (the old 1 ms sleep's measured worst was 1,633 us) | ESTIMATE (code reading); the hardware number comes from the probe below, MEASURED when in | KOS kernel/thread/sem.c sem_signal (no reschedule); wake-latency probe |
| The per-frame listener write signals without `thd_pass`: its cost on the main thread is not measured; the frame time with and without the yield comes from the b9 boot log. Each post still pays two context switches (to the audio thread and back) | ESTIMATE | code reading; review ruling |
| Load-time waits for the AICA to take a voice setup (al_bed.c voice_setup, knock.c wait_ready), the fade and shutdown ramps and the spike timing probe still sleep: they are one-off waits with no event to wait on | FACT | code |
| Cost: SH-4 text +384 B in the walk demo (al_mbox +180, al_bed +104, al_pool +68, walk_audio +32); knock.o +635 B text and +20 B bss with the probe (knock_lib.o +663 B, +20 B); knock_screen.o -4 B; data +8 B (the semaphore); AICA 0, DSP 0, VRAM 0 | MEASURED | sh-elf-size, 2026-12-04 |

## The mailbox itself

| Claim | Status | Evidence |
|---|---|---|
| One producer (the game loop), one consumer (the audio thread), one CPU: no lock, compiler barriers only; the SH-4 does not reorder its own stores as seen by another thread on the same core | FACT | src/core/al_mbox.c |
| The listener copy is guarded by a sequence counter, odd while a write runs; the reader never spins on it (a higher-priority reader spinning would starve the writer), a torn read returns 0 and the reader keeps its last copy one more tick | FACT | al_mbox_get_listener |
| A full ring (32 events) drops the newest event and counts it (`al_mbox_dropped`) | FACT | al_mbox_post |
| The listener's `visible` mask has one bit per room, 16 rooms: a level with more needs a wider mask | FACT | al_mbox.h al_listener_t |
| Sizes: listener 24 B, event 20 B; static RAM 684 B (listener, 32 x 20 B ring, counters); al_mbox.o text 592 B, data 8 B (the semaphore); no heap; AICA 0, DSP 0, VRAM 0 | MEASURED | sh-elf-size, 2026-12-04 |
| The style pass of al_mbox.c and al_mbox.h (header, docs, braces, one field a line) changes no byte: al_mbox.o and all 25 src objects build identical with the old and new header | MEASURED | sh-elf-gcc -O2 project flags, objdump, 2026-12-04 |

## Wake-latency probe

In the Knock's spike TIMING block (silent, no extra disc), after the `thd_sleep(1)` probe: a helper thread posts 200 wakes 3 ms apart through `al_mbox_wake` (signal, then `thd_pass`), stamping the time first; the audio thread times each return of `al_mbox_wait` against the stamp and counts only wakes with a new post (the pad loop also wakes it). The 64-bit stamp is written as two words, so a wake between them gives at most one biased sample a post. Results 7 and 8 of the END screen (rows now 40 px apart, 8 rows) and one serial line: average and worst in us; -1 = no wake arrived.

The probe adds about 0.6 s (200 x 3 ms) to the timing block, before the script clock starts; the blocks after it keep their times.

KOS path: `sem_signal`, `sem_wait`, `sem_wait_timed`, `sem_trywait` (kos/sem.h), `thd_pass`; the probe adds `thd_create`, `thd_join`, `timer_ns_gettime64`. The host checks build the mailbox against a counter stand-in in tools/al_host_kos.h that never blocks.

## Open

- OPEN: hardware numbers for spike results 7 and 8.
- The Knock's idle wait depends on the pad loop's per-frame wake; the AICA start polls stay at 1 ms.

## Related

- [Outdoor beds of the yard](walk-outdoor.md)
- [Host test first](../methods/host-test-first.md)
