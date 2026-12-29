---
name: default-self-by-owner-kind
description: "Self in a generic default: left open for a type's type parameter (the implementer fills it in), but the type called on for a method's; one rule, GenericSolver::_SelfForDefault"
updated: 2026-12-29
---

`Self` in a generic parameter's default is worked out in one place, `GenericSolver::_SelfForDefault`, for type and comp
defaults alike, and put in last by `_CrossSubstitute`, wherever it is in the default (`T = Bx[Self]`):
- what the use pinned `Self` to, if it did: a method called on a type other than the one declaring it
  (`PinSelfToReceiver`);
- nothing for a *type's* type parameter (`cls Eq[Rhs = Self]`): it stays open, for whatever implements the type;
- otherwise the type the owner is written for. A method called on its own type pins nothing, so this is that type.

**Why:** until 2026-12-29 a method's type default was left open as a type's is. Called on its own type, the instance
(`P::f[T=Self]`) was not concrete, so was called but never generated: a link error, and an ICE with a constraint (bug 131).

**How to apply:** the gtests do not link, so a call that analyses can still have no body; check such a fix with
`check-default-values.sh` or a program that runs. Related: [[default-self-in-constraints]], [[spp-self-type-resolution]].
