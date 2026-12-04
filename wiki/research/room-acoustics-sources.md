---
title: Room acoustics sources: absorption coefficients, air absorption, Sabine and Eyring
tags: [research, room-acoustics, absorption, reverb, sources]
updated: 2026-12-03
sources: [pyroomacoustics (LCAV, MIT licence): pyroomacoustics/data/materials.json (absorption table), pyroomacoustics/acoustics.py (rt60_sabine and rt60_eyring), pyroomacoustics/room.py (air-absorption table, lines 508 to 536); chart and text search results listed under Open; wiki/hardware/ledger-aica.md; wiki/research/the-knock.md]
---
# Room acoustics sources: absorption coefficients, air absorption, Sabine and Eyring

**What you will learn:** the absorption coefficients at 125 Hz, 500 Hz and 4 kHz for the surfaces the room model needs, the air-absorption term, the Sabine and Eyring formulas, the critical-distance formula, and when Sabine fails for a small room.
**For:** the room-model work that bakes reverb from mesh geometry, per face and per band.

Status: REPORTED unless the row says otherwise (DISPUTED, OPEN). Each REPORTED value was read from a public library's data file, and the library cites no origin for its coefficients. The origin of each row must be checked in a standard acoustics text before the room model uses it. Values are not copied from any text. Where a row has no source, it is OPEN.

## 1. Absorption coefficients (energy absorption, 0 to 1)

The library's band list is 125, 250, 500, 1000, 2000, 4000 and 8000 Hz. Each row below takes the 125 Hz, 500 Hz and 4 kHz values, which are the first, third and sixth entries of the arrays with six or seven values.

| Surface | Library entry | 125 Hz | 500 Hz | 4 kHz | Status |
|---|---|---|---|---|---|
| Concrete, smooth, unpainted | `unpainted_concrete` | 0.01 | 0.02 | 0.05 | REPORTED |
| Concrete, rough | `rough_concrete` | 0.02 | 0.03 | 0.07 | REPORTED |
| Plaster (painted), hard-surface average | `hard_surface` (no plaster-only entry) | 0.02 | 0.03 | 0.05 | REPORTED; plaster-only value OPEN |
| Brick, rendered | `brickwork` | 0.01 | 0.02 | 0.04 | REPORTED |
| Brick, smooth, painted, flush pointing | `smooth_brickwork_flush_pointing` | 0.01 | 0.02 | 0.02 | REPORTED |
| Brick, rough stucco | `brick_wall_rough` | 0.03 | 0.03 | 0.07 | REPORTED |
| Tile, ceramic, smooth | `ceramic_tiles` | 0.01 | 0.01 | 0.02 | REPORTED |
| Glass, 3 mm single pane | `glass_3mm` | 0.08 | 0.03 | 0.02 | REPORTED |
| Glass window, 0.68 kg/m² | `glass_window` | 0.10 | 0.04 | 0.03 | REPORTED |
| Wood panel, 16 mm on 40 mm studs | `wood_16mm` | 0.18 | 0.10 | 0.07 | REPORTED |
| Wood floor, stage type, over airspace | `stage_floor` | 0.10 | 0.06 | 0.06 | REPORTED |
| Plywood, thin panelling | `plywood_thin` | 0.42 | 0.10 | 0.06 | REPORTED |
| Carpet on concrete, thin, cemented | `carpet_thin` | 0.02 | 0.08 | 0.40 | REPORTED |
| Carpet on concrete, 10 mm soft | `carpet_soft_10mm` | 0.09 | 0.21 | 0.37 | REPORTED |
| Carpet, thick: 9.5 mm tufted on hair pad (3 kg/m²) | `carpet_tufted_9.5mm` | 0.10 | 0.62 | 0.88 | REPORTED |
| Metal sheet, solid | none; the only metal entry is a ceiling panel backed by absorbing tiles | OPEN | OPEN | OPEN | OPEN |
| Curtain, studio, 22 cm from wall | `studio_curtains` | 0.36 | 0.51 | 0.76 | REPORTED |
| Curtain, cotton 0.5 kg/m², draped to 3/4 area, 130 mm from wall | `curtains_cotton_0.5` | 0.30 | 0.65 | 0.71 | REPORTED |
| Open doorway | not in the table: an open area absorbs its full area | 1.0 | 1.0 | 1.0 | Convention (textbook source OPEN) |
| Closed wooden door (for comparison) | `wooden_door` | 0.14 | 0.06 | 0.10 | REPORTED |

**Cross-checks.** A chart in a search result gives the same values as the library for smooth unpainted concrete (0.01, 0.02, 0.05) and for the studio curtains (0.36, 0.51, 0.76). It gives smooth plaster as 0.01, 0.02, 0.05 (the library has no matching entry), and painted brick as 0.01, 0.02, 0.03 (the library gives 0.02 at 4 kHz for the flush-pointed entry). Where compared, the values agree within 0.01 or 0.02. Two charts give different rough-concrete values at their highest band shown (0.07 in one, 0.10 in the other), so the rough-concrete 4 kHz value is DISPUTED between sources.

**Sources to check the rows against (cite only; copyrighted; not read in this pass):** Egan, *Architectural Acoustics*; Everest and Pohlmann, *Master Handbook of Acoustics* (its appendix on selected absorption coefficients is listed in a search result); Kuttruff, *Room Acoustics*; Kinsler, Frey, Coppens and Sanders, *Fundamentals of Acoustics*. The coefficients in each are the source's own values; this page does not copy a table from any of them.

## 2. Air absorption

The library's table gives the energy attenuation coefficient *m* in 1/m, in units of 10⁻³ (REPORTED: `pyroomacoustics/room.py`, the air-absorption table).

| Temperature | Relative humidity | 4 kHz *m* (1/m) | 4 kHz in dB per metre |
|---|---|---|---|
| 20 °C | 30 to 50% | 5.8 × 10⁻³ | 0.025 |
| 20 °C | 50 to 70% | 4.1 × 10⁻³ | 0.018 |
| 20 °C | 70 to 90% | 3.5 × 10⁻³ | 0.015 |

The dB column is ESTIMATE: 10·log10(e) ≈ 4.343, times *m*. A typical room at 20 °C and 50 to 70% humidity uses 4.1 × 10⁻³ per metre, about 0.018 dB per metre at 4 kHz.

The ISO 9613-1 method is the usual reference for this value. Its tables are sold by ISO (REPORTED: the standard's listing); a 1967 NASA contractor report by Harris gives tabulated values for 20 °C and 50% humidity (REPORTED: a search result, not read here).

## 3. Sabine and Eyring

The library's implementation (`pyroomacoustics/acoustics.py`, functions `rt60_sabine` and `rt60_eyring`, REPORTED) takes the total surface *S* (m²), the volume *V* (m³), the mean absorption *a*, the air attenuation *m* (1/m) and the speed of sound *c*:

- Sabine: RT60 = (24 ln 10 / c) · V / (a·S + 4·m·V). At c = 343 m/s the constant is 0.161 s/m.
- Eyring: RT60 = (24 ln 10 / c) · V / (−S·ln(1 − a) + 4·m·V), with the same air term.

Without air attenuation, the two differ only in the absorption term: Sabine uses *a*, Eyring uses −ln(1 − *a*). For small *a* they agree (ESTIMATE: −ln(1 − *a*) ≈ *a*).

## 4. Critical distance

The critical distance is where the direct sound and the reverberant sound have the same level (REPORTED: the forms below come from search results and the library documentation, not from a textbook read in full).

- r_d = √(Q·R / 16π), with R = S·ᾱ / (1 − ᾱ) (REPORTED: a university acoustics lecture). 1/√(16π) ≈ 0.141, so r_d ≈ 0.141·√(Q·R) (ESTIMATE: arithmetic).
- Q is the directivity factor: 1 in free space, 2 for a source on a floor, 4 at a wall edge, 8 in a corner or for a directional loudspeaker (REPORTED: the same lecture).
- With Sabine's RT60, the same result is r_d ≈ 0.057·√(Q·V / RT60) (REPORTED: a search result; ESTIMATE that the constant follows from the first form).

## 5. When Sabine fails, and when Eyring is better

- Both formulas assume a diffuse field with evenly spread absorption. A small room, a room with uneven absorption, or a room with few modes breaks that assumption (REPORTED: MathWorks documentation of the Sabine equation; ESTIMATE that a closet is such a room).
- Sabine overestimates RT60 as absorption rises, and Eyring underestimates it. The gap grows with absorption (REPORTED: a 2026 preprint, not peer reviewed, with maximum errors of about 24% for Sabine and 16% for Eyring over the range it tested).
- At low absorption the two agree. Above a mean absorption of about 0.2, Eyring is the better of the two (ESTIMATE, from the formulas above and the preprint).
- For a closet with a short decay (the knock script's closet beat, RT60 0.2 s), absorption is high and the room is small. Eyring is the better of the two formulas, but neither assumes a diffuse field well at that size. A measured decay or a ray or image method is needed to fix the value (OPEN).

## 6. What the room model can use now

- The absorption rows above, per face, for the 125, 500 and 4 kHz bands, each marked REPORTED until its origin is checked.
- The air term *m* at 4 kHz, from the library table: 4.1 × 10⁻³ per metre at 20 °C and 50 to 70% humidity.
- Eyring with the air term for rooms with high absorption, and Sabine for low absorption.
- Critical distance from the diffuse-field form, with the directivity of each source.

## 7. Open

- The origin of each library row: OPEN (check against the textbooks listed above).
- Metal sheet: OPEN (no entry).
- Plaster-only and rough-concrete 4 kHz values: OPEN and DISPUTED respectively.
- ISO 9613-1 table values: OPEN (not read).
- A closet-sized decay check: OPEN (test: a measured decay in a small room, against both formulas).

## Related

[The room demo script](the-knock.md), [the AICA ledger](../hardware/ledger-aica.md), [the reference clip analysis](reference-clip-analysis.md), [the DSP spatial-audio libraries](dsp-spatial-libraries.md).
