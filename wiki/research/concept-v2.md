---
title: Concept v2: making the rear turn legible
tags: [research, demo, listening, cues]
updated: 2026-12-03
sources: [wiki/research/the-knock.md; wiki/research/decoder-options.md; search results and publisher pages listed under Sources]
---
# Concept v2: making the rear turn legible

**What you will learn:** what makes a rear sound readable to a listener without a surround decoder, how earlier games staged a turn with sound, what a viewer needs in the first seconds of a beat, and which free sound packs could supply the sounds.
**For:** the team rebuilding the demo as a visible scene: corridor, room, turn.

The first listening build (b2) did not let a listener say which part was the turn. Concept v2 keeps the same beats but makes the scene visible, so the turn has a picture as well as a sound. No tones and no sweeps are used anywhere in this note.

## Observation

- A listener on build b2 could not say which part was the turn. OBSERVED: a listening, no figures recorded (2026-12-03).

## 1. What makes a rear cue legible without a surround decoder

**Binaural rendering of a stereo pair.** Non-individual head-related filters cause front-back confusion. REPORTED: Ngan et al. (2010), reported in the paper at https://www.ieda.ust.hk/dfaculty/so/pdf/Ngan-et-al-2010-Ergonomics.pdf; a 2025 arXiv preprint (https://arxiv.org/pdf/2510.09161) reports that head tracking removes almost all front-back confusions for every binaural rendering. Head tracking is not available in a seated, static listening test.

**What the static case has.** The listener has no head motion to resolve front and back. ESTIMATE: a static binaural rendering of a rear knock will often sit in front or in the head. Test: the control test in [decoder options](decoder-options.md), test 16.

**Spectral cues.** Narrowband noise moves its apparent location as the centre frequency rises: REPORTED from an abstract (Springer, DOI 10.3758/BF03204889): between 8 and about 12 kHz, and back in front at 13 to 14 kHz. Blauert's bands for rear placement are DISPUTED: one secondary summary puts a rear band near 8 kHz (https://pmc.ncbi.nlm.nih.gov/articles/PMC2814998 and the summaries it cites), while a 2022 paper lists 1 kHz for rear and 8 kHz for above (https://acris.aalto.fi/ws/portalfiles/portal/91320765/Directional_Band_ICA2022.pdf). Rule we follow: keep high-frequency content (above 8 kHz) in the rear knock and test it.

**Distributed cues.** REPORTED: a 2009 study found front-back cues across several separate frequency regions, not one band (https://web.pa.msu.edu/acoustics/vrx.pdf). A knock with broad content should therefore carry the cue in more than one place.

**Transients and decorrelation.** OPEN. The searches did not return a source on broadband onsets or decorrelated room tails for front-back localisation. Test: the same rear knock with and without a decorrelated tail, on the listening path.

**A visual and a verbal cue.** The strongest cue available here is the picture. REPORTED: synchronous sound and light speed up orienting responses, and sound moves the eye more slowly than light (Ho, Gray and Spence, 2013, https://www.neuroscience.ox.ac.uk/publications/410113; a 1996 study summarised in https://pmc.ncbi.nlm.nih.gov/articles/PMC4338612). A narrator line such as "behind you" would add a label, but it is speech, not a cue of direction, and it changes the sound design. ESTIMATE: a visible door or doorway at the rear, shown before the knock, does most of the work.

## 2. How earlier games staged a turn with sound

**The 2001 style-reference title.** OPEN: no source found. No developer statement or interview on positional rear staging was located. Search returned press on gunfire design (REPORTED: a sound designer describes tuning gunshots by ear, https://www.pcgamesn.com/max-payne-2-the-fall-of-max-payne/the-gunsmiths-max-payne-2) and no source on rear cues. Treat the title as a feel reference only, as the plan already states.

**A 1998 stealth title.** REPORTED, secondary: sound was the main channel for guards to reveal their location and state, and the audio engine modelled propagation through surfaces (Game Developer interview summarised by PC Gamer, https://www.pcgamer.com/au/20-years-ago-thief-the-dark-project-defined-the-stealth-game/). A GDC 2002 slide set lists sound propagation among the simulated systems (https://www.scribd.com/presentation/720268810/RandySmith-GDC-2002; a slide copy, incomplete). This shows sound-only location was a design goal in that era. It does not give a turn recipe.

**Other titles.** OPEN. Not researched within this note.

## 3. What a viewer needs in the first 3 seconds of a beat

- **The scene first.** The door, the corridor and the room must be visible before the sound moves. ESTIMATE.
- **Sound and picture together.** The knock and its visual impact should align within about 20 ms. REPORTED: the synchrony judgement peaked when the sound lagged the light by about 22 ms (Ho, Gray and Spence, 2013).
- **Give the orienting response time.** Head and eye turns to sound are slower than to light (REPORTED: a 1996 study summarised in https://pmc.ncbi.nlm.nih.gov/articles/PMC4338612). ESTIMATE: the moving knock should start about 1 s after the visual cue, not at the same instant. Test: the viewer test below.

## 4. Free sound packs (CC0)

All four pages were read on 2026-12-03 (REPORTED: a fetch of each publisher page; verify the licence in each download's readme before shipping).

| Pack | Licence line | Contents by tag or name | Fit |
|---|---|---|---|
| Impact Sounds (https://kenney.nl/assets/impact-sounds, 130 assets) | CC0 | impact, foley | Possible knock source; check for a knock or wood hit |
| RPG Audio (https://www.kenney.nl/assets/rpg-audio, 50 assets) | CC0 | footstep, foley, weapon | Footsteps; the 1a and corridor beats |
| Interface Sounds (https://kenney.nl/assets/interface-sounds, 100 assets) | CC0 | interface, click, button | Does not fit |
| Sci-Fi Sounds (https://kenney.nl/assets/sci-fi-sounds, 70 assets) | CC0 | sci-fi, space, engine | Does not fit |

- No Kenney door pack appears on any of the four pages (REPORTED). A door pack from another publisher exists on a community asset site under CC0 (https://opengameart.org/content/door-open-door-close-set); its author is not confirmed, so it is not Kenney's and needs its own licence check.
- If any pack is used, record it in the repository's third-party notices with its licence line and its source page (ESTIMATE: the repository's rule for third-party assets).

## Recommendations for concept v2

1. Show the door or doorway behind the listener in the first second of the 1c and 4d beats.
2. Align each knock's visual impact with its onset (within about 20 ms).
3. Give the turn a visible start, about 1 s after the cue (ESTIMATE).
4. Keep high-frequency content in the rear knocks, and test a decorrelated tail (OPEN).
5. Use Impact Sounds and RPG Audio after the licence check, and add the door sound from a separate, checked source.

## Tests

- Viewer test: the same three beats (corridor, room, turn) with and without the visible door, with a short question after each beat: which part was the turn? Record the answers as OBSERVED.
- Control test on the listening path: test 16 in [decoder options](decoder-options.md).

## Open

- Whether a narrator line helps, and by how much (test: the viewer test with and without it).
- Other staged-turn examples from the era (not researched).
- Transient and decorrelation cues for front-back (OPEN).

## Related

[The Knock: the room demo script](the-knock.md), [decoder and listening paths](decoder-options.md), [open questions](../open-questions.md).
