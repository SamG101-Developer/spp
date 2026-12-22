______________________________________________________________________

## name: pr-review-local description: Run the CI pull-request review (.github/review/prompt.md) locally on this branch's changes before pushing, and report confirmed findings in the terminal. Use when asked to review the branch, review before push, or run the PR review locally.

# Local pull-request review

The CI review (`.github/workflows/_claude_review.yaml`) follows `.github/review/prompt.md`. This skill runs the same
review on the local branch, so its findings come before the push instead of after.

Read `.github/review/prompt.md` and follow it: the bar for reporting, the project context, the area split, one review
subagent per area in parallel, a fresh refuting subagent per finding, and the checklists. Change only what follows.

## Scope: the local branch, not a PR

- The change is everything this branch adds to `master`, committed or not: `git diff master...HEAD` plus
  `git diff HEAD` (staged and unstaged). Include new files `git status --porcelain` lists as untracked, except under
  `.triages/` outside `notes/` and `upstream-watch.md` (never tracked, see conventions/triage-docs-not-staged).
- Wherever the prompt says `gh pr diff <number> -- <files>`, give the subagents the equivalent: `git diff master...HEAD -- <files>` and `git diff HEAD -- <files>`, and the file for an untracked one.
- Wherever it says `gh pr view`, use `git log master..HEAD` for the commits. There's no PR title or body.
- If the user names another base or a commit range, use that instead of `master`.

## Verifying: running code is allowed

The CI reviewer cannot build or run anything. Locally, a verifier may settle a claim by compiling a one-file program
with the existing `spp` binary (build/spp-probe-harness: a scratch copy of `tests/test_outputs/{spp.toml,ffi,vcs}` in
the scratchpad, one project per concurrent probe). Say which binary was used and that it may predate uncommitted
changes, unless its timestamp is newer than every changed source. Do not rebuild the compiler, run the gtest suite,
or edit any file in the checkout: this is a review, not a fix.

## Output: report, do not post

- Post nothing to GitHub and make no commits.
- Print one entry per confirmed finding, most severe first: `file:line`, the claim, the failing scenario, the
  evidence, and the fix the prompt's inline comment would suggest. Mark each as reproduced (a probe showed it) or
  read (confirmed from the code).
- Then a summary: the areas reviewed with file counts, the number of findings, and anything not reviewed. With no
  findings, say so plainly.
- Ask before fixing anything: the user decides which findings to act on.
