---
name: local-review-before-push
description: Run the pr-review-local skill before a branch's first push; it is the CI Claude review's prompt run on the local diff
updated: 2026-12-21
---

Before the first push of a branch (and before pushing a large follow-up), run the `pr-review-local` skill
(`.claude/skills/pr-review-local/SKILL.md`). It follows `.github/review/prompt.md`, the same prompt the CI review job
(`_claude_review.yaml`) runs, on `git diff master...HEAD` plus uncommitted changes, and prints confirmed findings
instead of posting them. Unlike CI, its verifiers may compile probe programs with the existing `spp` binary.

**Why:** PR #188's CI review (2026-12-21) found five real issues the agents making the changes had missed: another
route to a fixed bug, a namespace dropped by a type walk, a test script that passed on a failed build, a crash on a
case subject not tested, and a note made false. The agent making a change checks what it intended; a fresh reviewer
with the checklists and a refuting verifier finds the routes nobody had in mind, and each one found in CI costs a
push-and-fix round.

**How to apply:** after the change builds and its targeted tests pass, run the skill, fix what it confirms (with a
test each, conventions/add-tests-even-if-failing), then push. Improve `.github/review/prompt.md` itself when a review
misses something, so CI and local stay the same review. Related: [[build-workflow]].
