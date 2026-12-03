---
title: Where to start
tags: [start]
updated: 2026-12-03
sources: [wiki/README.md, wiki/STRUCTURE.md]
---
# Where to start

**What you will learn:** the reading order, and how to add to the wiki.
**For:** a new reader, and an automated reader starting work in this repository.

## Reading order

1. [What it is](what-it-is.md): the chip and the plan in one page.
2. [The AICA ledger](../hardware/ledger-aica.md): read the rows for the part you are changing.
3. [Errata](../errata/README.md): check whether your source disagrees with another.
4. [Open questions](../open-questions.md): find the test that would settle a row.
5. [Maturity](../status/maturity.md): check how far a part has gone before you build on it.

## Adding a fact

1. Give it the next free ID in the ledger.
2. Write the claim in your own words, with a status tag from the legend.
3. Name the source: a document and section, or a repo file and commit.
4. Name the test that would settle it, or write "none" if it is settled.
5. If two sources disagree, add an errata row and state the rule.

## Rules to keep

- Status is stated with a legend tag only.
- Numbers from estimates and measurements are never mixed in one row.
- Use the neutral wording set out in [the structure file](../STRUCTURE.md).
