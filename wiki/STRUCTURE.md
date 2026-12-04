---
title: Wiki structure
tags: [meta]
updated: 2026-12-03
sources: [wiki/README.md]
---
# Wiki structure

**What you will learn:** how this wiki is laid out and kept: the tree, the page template, the ledger row, the status legend and the rules.
**For:** whoever adds a page or a row, and automated readers of the wiki.

The layout follows the wiki of the SH4DER-PVR project (read 2026-11-25; its name is left out here under rule 12). It is sized to what this project has.

## Tree

```
wiki/
  README.md               landing page: what this is, how to read a page, the tree
  INDEX.md                one line a page: path | title | tags | updated | summary
  llms.txt                short summary for automated readers: start, ledger, methods, open questions
  STRUCTURE.md            this file
  glossary.md             terms used on the pages
  open-questions.md       every OPEN item, with the test that would settle it
  start-here/             what it is; where to start
  status/maturity.md      one row a part: PROTOTYPE, ALPHA, BETA, STABLE, with its evidence
  hardware/ledger-aica.md the ledger: one row a fact, stable IDs
  methods/                host test first; the maths rule; DSP probe safety; address offsets; benchmarking
  modules/                one page a source module: what it owns, its call order, its numbers, design reasons
  research/               research notes: the Pro Logic II plan, the room demo script, decoder options
  errata/README.md        one entry a conflict: the claims, who says what, the rule we follow
```

File names are lowercase, with hyphens. Links are relative.

## Ledger row

One row a fact. The ID never changes, even when the fact moves.

| Field | Content |
|---|---|
| ID | `AICA-001` and up. Ranges are kept in the ledger's header. |
| Claim | One sentence, in our own words. |
| Status | One tag from the legend. |
| Evidence | The tag's required content (see the legend). |
| Source | The document (with section or page), or the repo file (with the commit), that holds the detail. |
| Test | The test that would measure it, or "none" if it is settled. |
| Used by | The pages and budgets that rest on the row. |

## Status legend

| Tag | Meaning | Required with it |
|---|---|---|
| MEASURED | Run on real hardware. An emulator is never evidence. | Date, number of units, photo or log name. |
| FACT | Stated in a primary document, or in source code we hold where the source is the behaviour. | Document and section, or file and line. |
| REPORTED | A third party says it: forums, encyclopaedias, manual summaries, emulator code or output, earlier notes. | Who, and where. Cited only. |
| OBSERVED | Seen by a person in a listening or look test, with no figure. | Who, the test, the date (or "not recorded"). No number may come from it. |
| ESTIMATE | Our arithmetic or model. | The model, and what it assumed. |
| DISPUTED | Sources disagree. | Every side with its tag, and the rule we follow until it is measured. |
| OPEN | Not known. | The test that would settle it. Listed in `open-questions.md`. |

## Page template

```
---
title: <name>
tags: [<kind>, <unit tags>]
updated: YYYY-MM-DD
sources: [repo paths with commit, or document sections]
---
# <Name>

**What you will learn:** one line.
**For:** who the page is written for.

One paragraph in plain sentences.

## Claims          table: the ledger rows this page rests on, by ID
## Open            what is not known, each with the test that would settle it
## Related         links
```

## Rules for every page

1. **Our own words.** Link to documents and repo files; do not copy them.
2. **Every number carries its status tag and its source.** MEASURED and ESTIMATE are never mixed in one row or one sum. A sum that includes an ESTIMATE is an ESTIMATE.
3. **Cite.** A claim names its source: document and section, file and line, or photo and log name.
4. **Unknowns are listed, not guessed.** An OPEN line with its test is worth more than a smooth sentence.
5. **One fact, one place.** The ledger holds the fact; other pages link its ID and do not restate the number.
6. **Neutral wording.** No project-role names, no names of automated helpers, no tool names, no personal names. Attribute a statement to its source, not to a person.
7. **Status is stated only with a legend tag.** Phrases about run state are not used. An unverified thing is ESTIMATE or OPEN, with the test that would settle it.
8. **Dates are absolute** (YYYY-MM-DD).
9. **Outside sources are cited, never copied.** Their licence is stated where it matters.
10. **Stable IDs.** INDEX.md lists every page in one line.

## INDEX.md and llms.txt

- `INDEX.md` lists every page, one line each: `path | title | tags | updated | summary`.
- `llms.txt` is the short guide for automated readers: an H1, a quoted one-line summary, then short sections (Start, Hardware ledger, Methods, Research, Errata, Open questions), each a list of links with what they answer.
