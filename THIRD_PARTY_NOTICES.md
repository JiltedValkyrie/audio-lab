# Third-party notices

Nothing from the source game's disc or files is in this repository. The owner supplies the disc; tools convert it at build time.

| Dependency | How we use it | Pin | Licence | Where it lives |
|---|---|---|---|---|
| SH4ZAM (Falco Girgis and contributors) | SH-4 math: XMTRX / FIPR, fast sqrt, sincos | tag v0.11.0 | MIT | cloned by `tools/fresh_deps.py` into `third_party/sh4zam` (git-ignored) |
| SH4DER-PVR (Jilted Valkyrie) | post-processing, per-vertex light and the soft self-shadow on the PVR; used at build time by tools/level_ao.c (host tool: tools/ao_bake_core.h for AO, include/sh4der_raytri.h for the shadow ray, two headers, ao_bake_core.h and sh4der_raytri.h, included as they are, with the owner's permission (Lead, 2026-12-03)) | commit 593bbe30f972d0b153a6ae79eb67a2eec93a31f6 | its own LICENSE, NOT MIT: free use in personal and commercial software; attribution to the original author required in credits / notices; source redistribution keeps the copyright and licence notices; not to be sold as standalone shading or effect source code, library, plugin or package. Use the whole repository; do not lift parts of it. | cloned into `third_party/sh4der-pvr` (git-ignored) |
| KATAM4RI (Jilted Valkyrie) | the first-person pistol: tools/gun_model.py reads the P365 model data (rs_model_p365, 8 boxes) from demo/proto/recoil_scene.h; the tracer follows rs_tracer / rs_draw_tracers (head width and colour from its weapon table) | commit 77b2494a42b641c5bf9f56c1ea28b33c1fab68eb | its own LICENSE, NOT MIT: free use in personal and commercial software; attribution to the original author required in credits / notices; source redistribution keeps the copyright and licence notices; not to be sold as standalone physics source code, library, plugin or package. Used with the owner's permission (Lead, 2026-12-03) | cloned by `tools/fresh_deps.py` into `third_party/katam4ri` (git-ignored) |
| ARM7fold (Jilted Valkyrie) | Q16.16 fixed-point maths for the AICA's ARM7DI: multiply, divide, square root, 3-vectors | commit 5d595dd85fa6c3fe97f5aaf49627b1c87c1743fd | its own LICENSE: free use in personal and commercial software; see the file for the attribution terms | git submodule `third_party/ARM7fold` |
| KOSMOS Maths (Jilted Valkyrie) | header-only SH-4 batch maths and kernels SH4ZAM lacks, built on SH4ZAM (not part of or endorsed by SH4ZAM) | commit 1871c1773f1d297b650d0f539c52e72a2ef1e8ad | MIT | git submodule `third_party/kosmaths` |
| KallistiOS (Simulant and contributors) | the Dreamcast SDK: PVR, AICA, maple, filesystem | v2.2.0-1050-g568c3404 | the KOS License (see its `LICENSE.KOS`) | external, `KOS_BASE` in `config/config.local` |
| mkdcdisc | builds the .cdi image | 2b98b0d | see its repository | external, `MKDCDISC` in `config/config.local` |
| FFmpeg | decodes the owner's source audio and video at build time (tools/build_assets.py, example) | any recent build | LGPL / GPL by build | installed tool, not shipped |
| Owner's sound-effects library | private audition and private test builds only; a disc image containing library sounds is never shared or released (the library cannot be redistributed with this project) | not versioned | the owner's licence; each pack has its own terms (not checked); never committed, never shipped | external, `SFX_DIR` in `config/config.local`, never vendored |
| FesliyanStudios footstep sounds (via the sound-effects library above) | walk demo footstep clips | not versioned | licence not read (OPEN); private builds only | external, `SFX_DIR`, never vendored |
| ProSFX Odyssey Design Elements, metal spike nail impact (via the sound-effects library above) | walk demo impact clip | not versioned | licence not read (OPEN); private builds only | external, `SFX_DIR`, never vendored |
| Military weapon sound pack (a description only; pack identity not found) | walk demo gunshot clip | not versioned | EULA and purchase record not read (OPEN); private builds only; no video or disc is shared until both are read | external, `GUN_DIR`, never vendored |
| Bluezone Eternity Ethereal (via the sound-effects library above) | walk demo ambient beds (hall, corridor, small room) | not versioned | Bluezone Eternity Ethereal: purchaser licence, private builds only; licence agreement PDF in the pack folder, summary in the sfx-sources page | external, `SFX_DIR`, never vendored |
| <Reference port or reader, example line> | reading aid for how the source game loads, or a reader for the source's file format; no code copied into this repo unless named here | pin it: <commit or tag> | <its licence, e.g. GPL-3.0 or MIT> | external checkout (`SOURCE_READER` in `config/config.local`), never vendored |

Delete the example line, or replace it with your own, before you publish the port. Any code you copy from another project keeps that project's licence and credit, and gets a row here.

<Game> is a trademark of its owner. This project is not affiliated with the owner of <Game> or its publisher.

## Dolby, surround output and how it was tested

- The surround output is an ordinary two-channel stereo signal that is matrix-encoded for surround decoders. The encoder is our own, written from public descriptions. It is not Dolby's encoder and contains no Dolby code, tables or tools.
- This project is not licensed, certified, approved or endorsed by Dolby Laboratories, and we hold no Dolby licence. Dolby's own encoders are licensed products, and the terms are in Dolby's licence agreements, which are not public. Whether a compatible matrix encoder of our own needs a licence has not been established, and this is not legal advice. Before any public release, or before using a Dolby name in marketing, check Dolby's trademark guidelines or take legal advice.
- Dolby, Dolby Atmos, Pro Logic and the double-D symbol are trademarks of Dolby Laboratories. They are used here only to say what the output is meant for and what it was tested with. We do not use Dolby logos.
- Test statement: "Tested on a real Sega Dreamcast connected to a capture card, listened to through Dolby Atmos for Windows spatial audio." Do not call the output "Pro Logic II compatible", "certified" or "approved" unless it has been checked on a Pro Logic II decoder (status: not verified).
- Sega and Dreamcast are trademarks of their owner. This project is not affiliated with Sega.
