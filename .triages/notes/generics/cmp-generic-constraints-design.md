---
name: cmp-generic-constraints-design
description: "cmp n: U32 and n > m" predicates; symbolic args must be implied by the caller's own predicates (syntactic), never deferred to the instance; overloads and sups ordered by IsWithin like type constraints
updated: 2027-01-01
---

Design decided 2026-11-19 (not yet implemented; full write-up in `.triages/docs_open/cmp-generic-constraints.md`):

- Syntax: the `and` chain continues after a `cmp` parameter's type, `cmp n: USize and n > 0`. The rest is one Bool
  comp-time expression. It may name any parameter of its group, `Self::` constants and `cmp fun`s.
- Concrete arguments fold and check (E78, E51 on a call). Symbolic ones (inside a generic) must be implied by the
  enclosing generic's own predicates where written, the same as a generic type symbol meeting its declared
  constraints in `UnmetConstraint`. Implication is syntactic after normalisation, with no arithmetic: unsigned
  wrap-around makes naive arithmetic unsound. An `and` (a chain too, `0 < k < 4`) is implied when each side is.
- Overloads and sups: ordered as type constraints are ([[narrower-overload-wins]], 2026-11-27): the narrower wins a tie,
  equivalent ones are E23/E60, and unordered ones are E52/E60 only where both apply. A predicate joins that order
  through `UnifyTypeIds` (`CompBindingsMeetConstraints`), with "within" being syntactic implication. The disjointedness
  fragment of 2026-11-19 is no longer needed.
- Inference is unchanged (a predicate binds nothing). Packs check per element.

**Why:** the maintainer wants constraints to hold all the way through generic chains (no C++-style late failure in an
instance), symmetric with type constraints.

**How to apply:** don't add deferral to instantiation, or a second ordering beside `IsWithin`. Widen implication only
soundly (intervals, then Fourier-Motzkin/Omega), never by guessing.

Related: [[pack-constraints-pairwise]], [[spp-generic-inference-is-one-way]], [[constraint-failure-on-a-call-is-e51]].
