---
title: Address offsets
tags: [method, aica, address]
updated: 2026-12-03
sources: [wiki/hardware/ledger-aica.md AICA-011, AICA-012; review note of 2026-12-03]
---
# Address offsets

**What you will learn:** why code stores AICA register offsets and not full addresses, and which base each side of the bus uses.
**For:** anyone writing code that touches the sound chip from the SH-4 or the ARM7.

The sound chip's memory map as Sega documents it is the ARM's view: sound RAM from 0, registers at 0x00800000. The SH-4 sees the same memory at other addresses, and an uncached alias exists. A value written with the wrong base lands in the wrong place, and it can look like a working write.

## The rule

- **Store offsets only.** A register is kept as its offset from the register base. The base is added at run time, by one function, for the side the code runs on.
- **SH-4 bases:** sound RAM at 0x00800000 (cached) or 0xA0800000 (uncached mirror); registers at 0x00700000 or 0xA0700000 plus the offset. The 0xA0 base is the uncached alias of 0x00 ([AICA-012](../hardware/ledger-aica.md)).
- **ARM bases:** sound RAM at 0; registers at 0x00800000 ([AICA-011](../hardware/ledger-aica.md)).
- **Do not** copy a full address from a document into code. Each document uses its own view.

## Check

On hardware, read one known register from both the SH-4 base and the ARM base, and confirm they show the same value. This is a test, not a fact, until it is run.

## Open

- The offset between the two register views is inferred from matching offsets in the drivers (see AICA-012). It is not stated in the Sega document.

## Related

[The AICA ledger](../hardware/ledger-aica.md), [DSP probe safety](dsp-probe-safety.md).
