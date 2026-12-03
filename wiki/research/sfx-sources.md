---
title: Sound sources for the demo: OpenGameArt candidates
tags: [research, sfx, licence, sources]
updated: 2026-12-03
sources: [OpenGameArt item pages, as listed below (all returned HTTP 403 to automated fetch; licence data are from search-result snippets, REPORTED); wiki/research/release-needs.md; wiki/research/concept-v2.md]
---
# Sound sources for the demo: OpenGameArt candidates

**What you will learn:** which OpenGameArt sounds could supply the demo's gunshots, door sounds, wood impacts and footsteps, and under which licence each could be used.
**For:** the team choosing sample sources for the demo, before any file is downloaded.

## Status of the data

The item pages on OpenGameArt returned HTTP 403 to automated fetches, so no licence, author, format, length or channel count below was read from a page. Each licence below is REPORTED from a search-result snippet. Every item must be opened in a browser, its licence line checked, and its download's readme checked before any file is used. No file has been downloaded, and nothing from these items is in the repository.

## Rules applied

- CC0 preferred.
- CC-BY allowed, with a row in the third-party notices and a credit.
- GPL, SA (share-alike) and NC (non-commercial) rejected.
- Dry mono preferred. No candidate's channel count is confirmed.

## Gunshots

| Item | URL | Licence (REPORTED) | Notes (REPORTED) | Decision |
|---|---|---|---|---|
| Gunshots (uploader kurt) | https://opengameart.org/content/gunshots | CC0 | Several shots per WAV file; an uploader note says there is some echo | Candidate; check for reverb in each file |
| Gunshot sounds | https://opengameart.org/content/gunshot-sounds | CC0 | Zip; pistol, rifle, carbine and shotgun; a comment says the ambient noise is heavy | Candidate only after listening |
| The Free Firearm Sound Library | https://opengameart.org/content/the-free-firearm-sound-library | CC0 | Many firearm types; a comment says raw versions are not archived on the page | Best CC0 candidate for gunshots; check the source files |
| Gun Sound Effects | https://opengameart.org/content/gun-sound-effects | not shown | A comment says the clips come from a share-alike source | Reject unless the licence is shown as CC0 or CC-BY |
| Gumichan01 "Shots"; Michael Klier "Futuristic Shotgun" | (not fetched) | CC-BY-SA 3.0 | Share-alike | Reject (SA) |

## Doors and knocks

| Item | URL | Licence (REPORTED) | Notes (REPORTED) | Decision |
|---|---|---|---|---|
| Various sound effects (uploader laleksic) | https://opengameart.org/content/various-sound-effects | CC0 | 27 phone-recorded effects, tagged door, wood and lock; a knock is not named | Candidate; check the file list for a knock |
| Door Open SFX (uploader Oiboo) | https://opengameart.org/content/door-open-sfx | CC0 | Includes door_open.wav | Candidate for the door open |
| Door Open, Door Close Set (uploader qubodup) | https://opengameart.org/content/door-open-door-close-set | CC0 | No knock tag | Candidate for open and close |
| 100 CC0 metal and wood SFX (uploader rubberduck) | https://opengameart.org/content/100-cc0-metal-and-wood-sfx | CC0 | Zip; door-related sounds included | Candidate for wood impacts |
| 4 door closes | https://opengameart.org/content/4-door-closes | not shown | | Unverified |
| Knock on the door (Freesound, not OpenGameArt) | (not OpenGameArt) | not shown | Uploader says it is free to use without credit | Not usable until its licence is checked |

No door-knock item with a CC0 licence was confirmed on OpenGameArt.

## Wood impacts and footsteps

| Item | URL | Licence (REPORTED) | Notes (REPORTED) | Decision |
|---|---|---|---|---|
| Different steps on wood, stone, leaves, gravel and mud (TinyWorlds) | https://opengameart.org/content/different-steps-on-wood-stone-leaves-gravel-and-mud | CC0 | Includes wood | Candidate for footsteps on wood |
| Footsteps on different surfaces (uploader congusbongus) | https://opengameart.org/content/footsteps-on-different-surfaces | CC-BY 3.0 | Sounds come from several freesound.org authors; check per-file terms | Allowed with a notices row and credit, after per-file checks |
| Step sound (walking) (uploader IgnasD) | https://opengameart.org/content/step-sound-walking | CC0 | Zip; format not stated | Candidate |
| Steps in wood floor (uploader mikeask) | (not fetched) | not shown | | Unverified |
| Wood, stone, snow and dirt footsteps (Jute) | (not fetched) | GPL 3.0 | | Reject (GPL) |
| Fantozzi's footsteps, grass, sand and stone | https://opengameart.org/content/fantozzis-footsteps-grasssand-stone | CC0 | Files are FLAC and OGG, 16-bit 44.1 kHz | Not wood; not a fit |
| 42 Snow and Gravel Footsteps | https://lpc.opengameart.org/content/42-snow-and-gravel-footsteps | CC0 | FLAC | Not wood; not a fit |

## Gunshot beat idea for the showcase (ESTIMATE)

A gunshot beat could replace or add to the knock. Three shots in one sequence: a dry shot at the front with no room, a shot at the rear through the surround send, and a shot into a room preset. Then the same shot in slow motion, pitched down and with the room tail left ringing. This follows the reference title's published sound practice: gunfire tuned by ear, varied repeats, layered impacts for the bullet-time start, and gunfire going muffled and distant in slow motion with a heartbeat under it (REPORTED, see [the reference title's sound](reference-title-sound.md)). The beat would show a room change in one sound, which the knock cannot show.

## Open

- Every licence above: OPEN until read in a browser and checked against the download's readme.
- Channel count of every file: OPEN.
- A dry knock on a door or wood: OPEN; no confirmed CC0 item.

## Related

[Release needs](release-needs.md), [the room demo script](the-knock.md), [concept v2](concept-v2.md).
