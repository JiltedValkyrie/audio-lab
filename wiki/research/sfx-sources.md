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

## Licence check: a gun pack held locally (2026-12-03)

**Status: OPEN. The pack cannot be used until its licence is confirmed from its purchase record.**

**What was inspected (metadata only; no file was copied, and nothing from the pack is in the repository):** a folder with an Unreal-style layout (game content folders with sound attenuation and weapon files), holding 186 WAV, 13 FBX and 13 T3D files, 21 + 5 texture files and one USD file. The folder has no licence, readme or EULA file. A second folder, for a different pack, is empty.

**(1) Identity: NOT FOUND.** Searches for the pack's name and its folder name returned no Marketplace or Fab listing with that title. Unreal's Marketplace and Fab both hold many weapon sound packs (REPORTED: a search result lists several, for example https://www.unrealengine.com/marketplace/en-US/product/modern-weapons-professional-sound-fx-library), so the publisher is unknown (OPEN). The purchase record in the publisher's account would settle it.

**(2) Licence for use outside Unreal Engine.** The binding EULA was not reached. The Fab licence page says its summary "is for your convenience only and is not legally binding" (REPORTED: https://www.fab.com/cla). That summary states:

- "Use the assets with any compatible tools (usage is not limited to Unreal Engine)." (REPORTED, non-binding summary, fab.com/cla) So other engines are permitted under the summary. Whether the EULA says the same is OPEN.
- Commercial use: "Use the assets commercially or privately," and "Commercially distribute your Projects with the Fab assets incorporated into it" (REPORTED, same summary).
- Modification: "Modify and adjust the assets in order to incorporate them into your Projects" (REPORTED, same summary). Conversion to PCM is a modification.
- Price tiers: Standard licences are held at a Personal or Professional tier, by the buyer's trailing revenue; the summary says both tiers grant the same rights (REPORTED, the Epic documentation page at https://dev.epicgames.com/documentation/en-us/fab/licenses-and-pricing-in-fab and fab.com/cla).
- Whether this pack is on a Standard licence: OPEN (identity unknown).

**(3) Video and redistribution.**

- Publishing a video that contains the sounds: NOT STATED in the summary (REPORTED absence). OPEN until the EULA is read.
- Redistribution: the summary prohibits "resell or redistribute the asset for free on a standalone basis" and permits "share the asset (directly, via a private repository or in the Project) with your collaborators" (REPORTED, fab.com/cla). Derived audio distributed as a standalone file is not addressed (OPEN). A disc image that holds converted sounds is a derived file; whether a disc counts as the Project or as a standalone distribution is OPEN.
- Older text quoted in a forum thread grants a non-exclusive licence to "privately use, reproduce, display, perform, and modify" the content (REPORTED, unreliable: the thread's version is unclear and conflicts with the summary). It is not the current EULA.

**Decision that follows from the status (ESTIMATE, not legal advice):**

1. Do not publish a video or a disc with sounds from this pack until the binding EULA and the purchase record are read.
2. Keep any converted files out of the repository, as the rule already requires.
3. For public material, use the CC0 sources listed above (Kenney and the OpenGameArt CC0 items) once their licences are checked in a browser.

**Open:** identity of the pack; the binding EULA text; whether video and derived-file redistribution are allowed; the licensee's purchase record (the project team states who the licensee is; this is not verified here).

## Licence summary: Bluezone Eternity Ethereal (2026-12-03)

Used for the three walk demo ambient beds (hall, corridor, small room). Source: the licence agreement PDF in the pack folder of the owner's library, read by Lead. Summary (REPORTED from that PDF):

- Purchaser only.
- Original projects, commercial or non-commercial.
- No sharing of the sounds.
- Not transferable.
- No reuse in sample packs or instruments.

Here: private builds only, never in git, never shared raw (THIRD_PARTY_NOTICES row).

## Related

[Release needs](release-needs.md), [the room demo script](the-knock.md), [concept v2](concept-v2.md).
