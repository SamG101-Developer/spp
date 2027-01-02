---
name: analyse-utils-module-map
description: "Where analyse::utils functions live: the 2026-09-28 reorg (old module → new module), the 2026-10-16 regrouping (fn_signatures, control_flow folded, twins moved), common_errors (2026-10-25)"
updated: 2026-12-27
---

On 2026-09-28, Phase 1 of `.triages/docs_closed/analyse-utils-reorg.md` moved and renamed modules with no logic change. The doc's
target-layout table is the map. Renames: type_utils→type_resolution, generic_bindings→generic_inference,
monomorphization_utils→monomorphization, overload_utils→overload_resolution, func_utils→fn_values,
cmp_utils→comp_time_intrinsics, mem_info_utils→memory_state, bin_utils→operator_desugaring.

**Out of analyse::utils:** resolution_index → `spp::lsp`; builtins → `spp::codegen`.

**New modules:** packs, marker_sups, self_type, member_lookup, control_flow, comp_generics, regions, borrows. (arg_naming was added then deleted the same day: generic naming is `generic_inference::NamedGnArgs`, fn naming is `overload_resolution`'s `BindSlots`.)

**Deleted modules:**
- The queue of function instances to analyse is in `scopes::InstanceStore` (`Enqueue`, `TakeNext`), drained by `MonomorphiseToFixedPoint`.
- assignment_utils went into regions (IsIdentifier/IsAttr/IsDeref).

**Promoted from anon to exported:** `monomorphization::PotentiallyGenerateGnSubstitutedPrototype` and
`regions::DescendToPart`/`RegionConsumed`, because their callers now live in other modules.
(`drop_utils::CheckDestructorStillReachable` was too, and is file-local again since the affine work; its walk is the
exported `drop_utils::RaiseIfPathStrandsDestructor`, which temporaries share.)

**Phase 2 shared helpers (same day), to use rather than hand-roll:**
- `type_members::SuperClassTypes` / `SuperClsNames`: a type's class sups.
- `memory_state::ScopeSnapshot` + `SnapshotSymbols` / `SnapshotScopes` / `RestoreSnapshot`.
- `memory_state::MarkInconsistentPaths`: merges branch and loop-exit states.
- `mem_utils::RaiseIfMoved` (`RaiseIfInconsistent` - initialized, moved, partially moved, escaping borrow - is file-local in mem_utils.cpp since 2026-10-02).
- `comp_generics::ResolveCompArg`: fold, else the bound value.
- `Symbol::ParamIdentity()`.
- `DedupVariableInnerTypes` is now `type_compare::VariantMemberTypes`.
- `MemoryInfo::MovedBy` clears partial moves itself.

**2026-10-16 regrouping** (functions moved to the module of their twin or their job):
- `ValidateInconsistentMemory`: memory_state → case_utils (beside `JoinBranches`, which replaced `ValidateInconsistentTypes` in N9.1).
- `CheckForConflictingOverload`, `SameSignature`, `CheckForConflictingOverride`: fn_values → new `fn_signatures`.
  fn_values imports overload_resolution again since 2027-01-01, for `BestRanked`.
- `VariantMembers`, `VariantMemberRefs`: type_compare → type_members (`OrderVariantMembers` removed, N14.8).
- `ConvertIsExprToFnCall` → `operator_desugaring::ConvertIsExprToCase`.
- `DoesTypeNameAGnParam` (from type_resolution) and `IsOrExtendsTemplate` (from type_members) → type_predicates.
- `RegisterSelf`, `RegisterProvisionalSelf`: sup_blocks → self_type.
- `IsDestructurePlaceExpression`: regions → destructure_utils. `regions::IsIdentifier` inlined.
- control_flow deleted; `Diverges` is in expr_utils.
- Renames: `IsTypeRecursive` → `FindRecursiveAttrType`; `IsIndexWithinBound` → `IndexBoundOf` (returns the bound).

**2026-10-25 (N6.11):** new `common_errors` for the checks that belong to no one area, each raising where it fails:
`RequirePrimary` (was 24 copies of `RaiseIf<SppInvalidPrimaryExpressionError>(not IsPrimaryExprTypeValid(..))`) and
`RequireNotBorrowed` (13 of `RaiseIf<SppSecondClassBorrowViolationError>(IsTypeBorrowed(..))`). Area raise helpers
(`mem_utils::RaiseIfMoved`, `borrows::RaiseIfConflictedUse`, `member_lookup::RaiseIfAmbiguous`, the
`visibility_utils` checks; `linear_utils` is gone, its drop collectors live in `drop_utils`) stay in their area, so the call site names it. `marker_sups::IsCopyMarker` /
`IsDropMarker` replace the spelled `IsA(*COPY / *DROP, ..)` kind checks.

**2026-10-25 (N7.2):** attributes are one walk: `type_members::GetAllAttrs` (name, type read where declared,
declaring scope), `AttrIndicesOf(attrs, name)` (every position of a name; shared by `GetFieldIndexInType` and the
object initializer) and `AttrAstOf(scope, name)` (the declaration). `GetAllAttrAsts` is gone. An object initializer's
arguments carry `AttrIndex`, their position in `GetAllAttrs`, which codegen places them by.

**Why:** memory files written before this date may name the old module. Most qualified names were rewritten, but
prose may still say e.g. "func_utils".

**How to apply:** check this map before grepping for a helper under an old module name. When scripting import fixes, only edit the failing TU:
adding imports to `utils/ptr.ixx` or `asts/utils/ast_utils.ixx` broke gcm loading ("Bad file data", "failed to load
pendings").

Related: [[variadic-pack-model]], [[diverges-single-definition]].
