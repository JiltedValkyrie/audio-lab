---
title: Reference: what a 2001 action title did with sound
tags: [research, reference, audio, eax, music]
updated: 2026-12-03
sources: [search results and secondary articles listed under Sources in this page; wiki/research/eaxefx.md; docs/prologic2-eax-plan.md]
---
# Reference: what a 2001 action title did with sound

**What you will learn:** what is known, and how well it is known, about the sound design of the 2001 PC action title that the demo takes as its style reference (named here for research identification only; see [release needs](release-needs.md) on the name).
**For:** the team deciding which sound features the demo copies in spirit, and which it must not claim.

Almost everything below is REPORTED from secondary articles and search snippets. Several fetches of developer and making-of pages failed, so the developer side is largely OPEN.

## Coverage

| Topic | Status | What we have |
|---|---|---|
| Gunfire design | REPORTED | The sound designer tuned gunshots by ear: avoid listener fatigue, vary repeats, make the player's weapons sound stronger than enemy weapons (https://www.pcgamesn.com/max-payne-2-the-fall-of-max-payne/the-gunsmiths-max-payne-2). |
| Bullet-time start sound | REPORTED | Layered impacts and explosions, pitched down (same source). The designer called the start sound partly accidental. |
| Slow motion | REPORTED | In slow motion, gunfire goes muted and distant, a rush of air follows, then a heartbeat (a video review's description; https://gamespot.com/videos/max-payne-video-review/2300-2831496/, read from a search snippet). |
| Sequel: bullet time 2.0 | REPORTED | The sequel layered more style on the same bullet-time sound design (https://www.pcgamer.com/uk/reliving-the-slow-mo-shootouts-of-max-payne-2, snippet). |
| EAX or environmental reverb | OPEN | No developer source found. A community thread says the executable and documentation show no EAX references and that DirectSound3D was used (ANECDOTAL, https://www.vogons.org/viewtopic.php?p=1370986; the page returned no body). |
| Sequel's EAX | REPORTED | The encyclopaedia's EAX table lists the title with no support note and the sequel as supported through a Creative driver utility, ALchemy (https://en.wikipedia.org/wiki/Environmental_Audio_Extensions, snippet). |
| Publisher requirements (2001) | REPORTED | DirectX 8 and a DirectSound-compatible sound card (https://legacy.3drealms.com/news/2001/06/max_payne_specs.html, snippet). |
| Room types, occlusion, obstruction | OPEN | Not found in any source read. |
| Music against ambience | REPORTED | The first two titles' music was composed by two named composers (https://en.wikipedia.org/wiki/Max_Payne_1 series snippet). A review praised the intermittent use of music and the environmental sound (GameSpot review snippet). Layering rules are not documented. |
| Music layering, stems | OPEN | The stems approach is described for a later title by its composers (VICE interview; not the 2001 title). |
| Interior and exterior transitions | OPEN | Not found. |
| Dream, flashback or hallucination treatment | OPEN | Not found for the 2001 title. The sequel's comic-style sequences used foley for their ambience (REPORTED, PC Gamer or PCGamesN snippet). |
| Developer postmortem or talk | OPEN | The 2001 postmortem was not reached. The making-of pages returned errors or no article body. |

## What the demo can take, in spirit (ESTIMATE)

- A short, varied, punchy knock for the main action, with a quieter, duller version behind a door.
- Slow-motion as a pitch and level change of the same knock, not a different sound.
- Music as sparse stings, not a bed under every room. This follows the review's praise and is an estimate.

## What the demo must not claim

- That the demo reproduces the reference title's EAX or room presets. Its EAX use is not documented; see the [EAX reference](eaxefx.md) for the EFX mapping instead.
- That any of the reference title's music, voices or effects are used. Those are the rights of their holders.

## Open

- Developer statement on EAX use, room types and occlusion: OPEN. Test: the 2001 postmortem or an interview with the sound designer.
- Dream and flashback treatment: OPEN.
- Music layering rules: OPEN.

## Related

[Release needs](release-needs.md), [walkable version questions](walkable-v3-questions.md), [the EAX reference](eaxefx.md).
