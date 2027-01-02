---
name: paths-look-outwards-once
description: "Only a path's first part is looked for outwards; TypeAnalysisTypeScope is for the one name it qualifies, cleared as that name is read"
updated: 2026-12-30
---

In `a::b::T`, `a` is looked for from here outwards, and `b` and `T` only in what comes before them (`Scope::FindNsScope`, `ShiftForNamespacedType`, `TypeUnaryExpressionAst::Analyse`). The left of `::` is looked for as a namespace before a value. `src/cc.spp` is the namespace `cc`, beside `main`, so `main::cc::f` is no path.

**Why:** later parts were looked for outwards too, so `main::cc::T` and `std::cc::T` built (open-bugs #129). That also hid a leak: `TypeAnalysisTypeScope` stayed set while a qualified name's arguments and constraints were analysed, and their `std::..` paths were found only by going outwards.

**How to apply:** `TypeIdentifierAst::Analyse` clears `TypeAnalysisTypeScope` as it reads it, so nothing else needs to. An E26 on `std` "in generated code" means a path is being read from inside a namespace again. Related: [[lazy-attach-clean-context]].
