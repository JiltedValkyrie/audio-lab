---
title: What a release version needs
tags: [research, release, licence, trademark]
updated: 2026-12-03
sources: [THIRD_PARTY_NOTICES.md (section "Dolby, surround output and how it was tested"); Kenney asset pages read 2026-12-03 (REPORTED); trademark record search 2026-12-03 (REPORTED); wiki/research/eaxefx.md; wiki/research/decoder-options.md]
---
# What a release version needs

**What you will learn:** what a release of the demo would need in licences, sounds, names and notices, and which items are still open.
**For:** the team deciding whether the demo stays a test or becomes a release.

A demo for the team needs little of this. A release needs all of it. Each item is tagged. Nothing here is legal advice.

## Already in place

- **Dolby wording.** The repository's third-party notices have a section, "Dolby, surround output and how it was tested" (FACT, `THIRD_PARTY_NOTICES.md`). It states that the project is not licensed or endorsed by Dolby, that no Dolby licence is held, that a compatible matrix encoder's licence need is not established, and that Dolby's trademark guidelines or legal advice must be checked before any public release or Dolby name in marketing. It also gives the only test statement allowed ("tested on a real Sega Dreamcast connected to a capture card, listened to through Dolby Atmos for Windows spatial audio") and forbids "Pro Logic II compatible" until a decoder check exists.
- **Our own sounds only.** The repository rule that no game asset from a disc enters git (AGENTS.md) applies to the release too (FACT).

## Needed before a release

| Item | Status | Note |
|---|---|---|
| Own sounds only: no sample from the reference title, its music or its voices | REPORTED (a rights position, not a legal review) | The reference title's music is by named composers (REPORTED). Their rights are theirs. |
| Kenney audio, CC0 | REPORTED | Impact Sounds and RPG Audio pages state CC0 (read 2026-12-03). Kenney models: the team says CC0 applies; the model pages were not read here, so check each model page. Record each pack in the notices. |
| Dolby legal review | OPEN | The notices say a licence need has not been established. Decision needed before any PLII output leaves the team. See [decoder options](decoder-options.md). |
| Dolby name in marketing | OPEN | Only after Dolby's trademark guidelines are checked. |
| Trademark: MAX PAYNE name | REPORTED | The US record lists MAX PAYNE as a registered and renewed word mark, owned by Take-Two (registration 2679975, from a search snippet of a trademark database). Take-Two bought the brand in 2002 (REPORTED, Game Developer). **The name must not appear in the title, the logo, the art, the store text or the file names of a release.** Legal review OPEN. |
| EAX numbers | OPEN | The preset values in the reference tables have no stated provenance. Copying the table verbatim keeps its MIT notice; re-derive by measurement instead (see [the EAX reference](eaxefx.md)). |
| OpenAL Soft EFX headers | REPORTED | LGPL version 2. Copying from them brings the LGPL terms. |
| KOSMOS Maths | OPEN | Needs its MIT notice recorded in the notices file and its licence read before use. |
| SH4ZAM, KallistiOS, ARM7fold | REPORTED | Each has its licence in the repository's pins and submodules; confirm each is listed in the notices before release. |
| Credit | OPEN | Whether a credit line is needed for each CC0 pack (none is required by CC0; the team may choose to credit). |

## Anything else on the list

- Store and marketing text must not use the reference title's name, the Dolby name beyond the notices wording, or the composers' names as endorsement.
- The demo's name must be a new name, checked against the trademark record before use (OPEN; the search returned the record only for the reference name).
- The test statement is the only hardware claim allowed in release text, until the decoder check passes.

## Related

[Reference title sound](reference-title-sound.md), [decoder options](decoder-options.md), [the EAX reference](eaxefx.md), [walkable version questions](walkable-v3-questions.md).
