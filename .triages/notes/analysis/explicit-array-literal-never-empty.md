---
name: explicit-array-literal-never-empty
description: "An ArrayLiteralExplicitElementsAst always has at least one element; every producer guards it, so Elems[0] is safe"
updated: 2026-12-12
---

`ArrayLiteralExplicitElementsAst::Stage7_AnalyseSemantics` and `_BuildType` read `Elems[0]` with no empty check, and
that is safe (checked 2026-12-12). Every way one is built has at least one element:
- the parser (`ParseLiteralArrayExplicitElements`) is `PARSE_ONE_OR_MORE`;
- a destructure's bound rest (`..b`, `local_variable_destructure_array_ast.cpp` `MakeRest`) that would bind nothing is
  rejected first with E32 (array destructure size mismatch), in `let` and `case` alike;
- a comp-time array value (`Scope::CompAstOf`, `CompKey::Part::Array`) comes from an explicit literal, or from a
  repeated one only when its count is `> 0` (`scope_comp_keys.cpp` `RawCompKey`, `kMaxExpandedRepeat`).

**Why:** an empty literal (no element type, no target) would read out of bounds; the guard lives in the producers,
not the AST.

**How to apply:** a new producer of this AST (or allowing `let [a, ..b] = [1]`, or expanding `[x; 0_uz]`) must keep
it non-empty or give the AST an element type for the empty case.
