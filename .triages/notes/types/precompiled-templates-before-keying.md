---
name: precompiled-templates-before-keying
description: "Tup/Var/FunXxx/Void templates are recorded once every name is declared (StampPrecompiledTemplates); a Var keyed before that was neither normalised nor flagged IsVariant, memoised; InstanceIdOfArgs ICEs now"
updated: 2026-12-30
---

The identity layer has no scope, so it recognises `Tup`, `Var`, the function types and `Void` through
`common_types_precompiled::TEMPLATE_SYMBOLS` (`PrecompiledSymbolOf` in `type_key.cpp`). A variant is canonicalised in
`InstanceIdOfArgs` only when its template is found there, and `HeaderOf` sets `IsVariant`/`VariantMembers` the same
way, memoised for good.

The templates used to be recorded by `StampPrecompiledTypes`, after Stage 3. `std::io`'s error aliases key their
variants in Stage 3, so those keys were made unnormalised (an inner variant not flattened into the outer one) and their
headers memoised as no variant: `let v: A or B = A()` then failed with E1. They are now recorded at the end of
`DeclareNames` by `StampPrecompiledTemplates`, before anything can ask for a declaration (`StartQueryingOnRead`: reading an alias
keys its target), and `InstanceIdOfArgs` ICEs if it runs before that. Stage 3 itself is gone.

**Why:** found while turning `Var` into an ordinary instance (2026-12-02); `IsTupTemplate`'s empty-pack rule had the
same latent ordering dependency.

**How to apply:** anything in `type_key.cpp` that compares against a precompiled template must only run once they are
recorded; add a new template to `StampPrecompiledTemplates`, not to `StampPrecompiledTypes` (which holds the concrete
types, some of them aliases, linked there). Related: [[variant-tag-order-is-address-order]].
