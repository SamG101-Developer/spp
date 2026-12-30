---
name: default-self-in-constraints
description: "A default's Self in a constraint (Ret=Self of Add[T]) is the implementer; read as a TypeAst in a sup block it became the block's type. Read the constraint keyed, Self open"
updated: 2026-12-22
---

`T: Add[T]` fills `Add`'s default as `Add[Rhs=T, Ret=Self]`, and that `Self` is `Add`'s: the type implementing it,
`T`. Keyed (`Scope::TypeIdOf`) it stays open (`HasSelf`, parameter 0). Read as a `TypeAst` with `TypeRef::Of` in a sup
block's scope, it resolved to the block's type, so `sup [T: Add[T]] Box[T]` checked `S32: Add[Rhs=S32, Ret=Box[S32]]`
and a pack block `sup [..Ts: Add[Ts]] Tup[Ts]` never attached (E26). A bare `T: Add` (both defaults `Self`) and a free
function's constraint were unaffected. Fixed 2026-12-22 in two places:
- `type_compare::UnmetConstraint`: its "`Self` on both sides as the type checked" fallback compares the constraint as
  keyed (`constraints_owner_scope.TypeIdOf`), not as `TypeRef::Of` read it.
- `GenericSolver::_ReadConstraints` (inference through a constraint): `Self` is read as the inferred type
  (`SubstituteSelfId`) before `UnifyInHierarchy`; unmatched there, a constraint naming another parameter is E78.

**Still open:** a `Self` written in a sup constraint means the block's type, but it is keyed open like a default's, so
`sup [T: Like[Self]] Box[T]` reads `S32: Like[S32]` (red test
`DISABLED_test_valid_sup_constraint_with_a_written_self_is_the_enclosing_type`). Substituting it where a constraint is resolved
(`GenericParameterTypeConstraintsAst`, `self_type::SubstituteSelf`) made every compile of std E109 on `Ord[Rhs=Self]`,
cause not found. Binding `Self` (parameter 0) to the checked type in `TypeBindingsMeetConstraints` broke `Range`
(`Ord`/`AddAssign` defaults); it is not needed with the fallback fixed.

**Why:** two "Self"s share one identity: a default's (the implementer) and one written in a sup block (the block).
Which is meant depends on where the token came from, which the key does not record.

**How to apply:** a constraint check compares a constraint by its key, with `Self` open, and reads that `Self` as the
type checked. Do not re-read a constraint's `TypeAst` in the declaring scope. Related:
[[constraint-checks-read-for-constraints]], [[pack-constraints-pairwise]], [[spp-self-type-resolution]].
