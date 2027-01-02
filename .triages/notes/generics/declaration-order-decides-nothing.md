---
name: declaration-order-decides-nothing
description: No choice may depend on the order things are declared in; several equal candidates are an ambiguity error
updated: 2027-01-01
---

Which overload, `sup` block or instance is chosen never depends on the order things are declared in. When several
candidates fit and none is better by the ranking rules, it is an ambiguity error (E52 for a call or a function value).

**Why:** the maintainer's rule (2026-12-31), on bug 157: a function value took one generic overload that fits, so swapping
two declarations changed which function ran, in silence. Fixed 2027-01-01: a call and a function value share one ordering,
`overload_resolution::BestRanked`.

**How to apply:** a loop over candidates that returns or keeps the first match is suspect: collect every match, rank, and
raise if several are left. Test with the declarations in both orders. See [[narrower-overload-wins]].
