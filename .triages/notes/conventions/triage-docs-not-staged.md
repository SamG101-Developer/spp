---
name: triage-docs-not-staged
description: In .triages only notes/ (and upstream-watch.md) are tracked; never git add docs_*, tickets, resources or other triage files
updated: 2026-11-30
---

Under `.triages/`, git tracks only `notes/` and `upstream-watch.md`. Triage docs (`docs_open/`, `docs_wip/`,
`docs_touchup/`, `docs_walkthrough/`, `docs_closed/`), `tickets/`, `resources/`, `diagrams/` and the loose `.md` files
stay untracked.

**Why:** Sam's rule (2026-11-30): triage docs are working material, not shared like notes, which steer every
contributor's Claude.

**How to apply:** when creating files under `.triages/`, `git add` only new notes. Leave every other new triage file
untracked, even where new files are otherwise staged.
