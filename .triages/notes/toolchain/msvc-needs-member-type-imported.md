---
name: msvc-needs-member-type-imported
description: "Calling through a member whose type another module defines (postfix->Op->To<..>()) needs that module imported; GCC/clang reach it transitively, MSVC errors C2027"
updated: 2026-12-26
---

`postfix->Op->To<X>()` with only `spp.asts.postfix_expression_ast` and X's module imported builds on GCC and clang,
but MSVC (x64 and ARM) fails with C2027 "use of undefined type 'spp::asts::PostfixExpressionOperatorAst'" and C2039
"'To': is not a member of 'std::unique_ptr<...>'": `Op`'s pointee is defined in
`spp.asts.postfix_expression_operator_ast`, which GCC and clang make reachable through the imports but MSVC does not.
Seen in run 42738268101 (2026-11-10, `linear_utils.cpp`'s `IsLinearTemporary`).

**Why:** the Linux and macOS builds pass, so the failure first shows on the Windows lanes, after a push.

**How to apply:** when a file calls a method on a member (`->Op`, `->Lhs`) of an AST it imports, import the
module defining that member's type too, as `regions.cpp` does for every postfix operator it touches.

Seen again in run 43328587771 (2026-11-12): moving a helper out of `SPP_MOD_BEGIN` (the static top-block layout,
[[internal-functions-static-top-block]]) made `UnboundPack`'s `lhs.To<IdentifierAst>()` fail with C2027 on
`ExpressionAst`. Inside the `extern "C++"` block MSVC had resolved it. When moving code out of `SPP_MOD_BEGIN`, check
the AST types it uses are imported directly.

Seen a third time in run 45315079822 (2026-11-24, `type_predicates.cpp`). Ninja stops at the first failed file, so
sweep before pushing rather than fixing one file per run: every `.cpp` calling through `Op` must import the module.

```sh
grep -rl 'Op->To<' sources/spp | xargs grep -L 'import spp.asts.postfix_expression_operator_ast;'
```

The next run (45382815297) failed on the `SPP_MOD_BEGIN` case instead: `inner_scope_expression_ast.cpp`'s static
helpers `RestoreDisplacedByIs` (since removed; `in->FindVarSymbol`, a `Scope`) and `OwnLetName` (`let->Var->To<..>()`, a
`LocalVariableAst`) had neither module imported. The grep cannot see that shape: check by hand every helper defined
above `SPP_MOD_BEGIN` that changed, listing each type it reaches through.

Seen a fourth time in run 46313405230 (2026-11-29, `generic_parameter_ast.cpp`'s `FindRuntimePart`). Since then the
`msvc-impl-units` pre-commit hook (`.github/precommit/msvc_impl_units.py`, `MEMBER_MODULES`) checks the `Op` case: a
`->Op->As<` / `->Op->To<` in a `.cpp` whose file, interface or own module does not import
`spp.asts.postfix_expression_operator_ast`. A new member with the same trap goes in that table. The `ExpressionAst`
case above (a `To<>` on a reference) needs real types, so is not checked.

Seen a fifth time in run 47012750631 (2026-12-03): `type_ast.cpp`'s `_AnalysisScope` read
`meta->TypeAnalysisTypeScope` with `spp.asts.meta.compiler_meta_data` not imported (C2027 on `CompilerMetaData`, which
the interface only forward-declares through `use_common`), and `tuple_literal_ast.cpp` had the same gap on
`meta->CompTimeResult`. `MEMBER_MODULES` now also checks `meta->` against that module.

Seen a sixth time in run 50517635136 (2026-12-19): `visibility_utils.cpp`'s `ImportedFrom` called
`FqName()->ToString()` and `Alias->Written->ToString()` (a `Shared<TypeAst>`) without `spp.asts.type_ast` (C2027 on
`TypeAst`). `MEMBER_MODULES` now checks `FqName()->` and `->Written->` against that module; `annotation_ast.cpp`
imports it too, though its use sits inside `SPP_MOD_BEGIN`.

Seen a fifth time in run 50561126482 (2026-12-20, `class_prototype_ast.cpp`'s `IsExtends`: `annotation.Name->ToString()`,
`AnnotationAst::Name` being a `Unique<ExpressionAst>`). The hook now checks `annotation.Name->` / `annotation->Name->`
too (`spp.asts.expression_ast`).

Seen again on `f8980cd1` (2026-12-26): `BodyFacts` gained tables holding a `TypeRef`, and `compiler_meta_data.cpp`,
which makes one (`MakeShared<BodyFacts>`), did not import `spp.analyse.scopes.symbols`: C2027 and "can't delete an
incomplete type". A `.cpp` that makes or destroys a `BodyFacts` imports the module of every type its tables hold.

MSVC is the non-conforming one. Interface dependency is transitive ([module.import]), and every interface unit a TU
has an interface dependency on is necessarily reachable ([module.reach]), so a definition there is reachable and the
type complete. Here `identifier_ast` -> `primary_expression_ast` -> `expression_ast` are all interface imports, and the
`use(...)` forward declaration and the definition are both `export extern "C++"` (one global-module entity). GCC and
clang follow the standard; MSVC only completes the type from a module the file imports itself.
