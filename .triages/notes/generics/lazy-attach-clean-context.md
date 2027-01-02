---
name: lazy-attach-clean-context
description: "The lazy sup attach (AttachOnRead) runs mid-analysis; it must start from a CleanContextGuard or it inherits e.g. TypeAnalysisTypeScope"
updated: 2026-12-31
---

`sup_attachment::AttachOnRead` attaches a scope's sups on first read, which can be inside any analysis: keying a type, or a lookup inside a qualified name. It used to inherit that analysis's meta. `std::option::Opt[Bool]` left `TypeAnalysisTypeScope` set, and `$IsSome` then failed E26 in `option.spp` (2026-09-29, it broke ./project).

**Why:** the attach is not part of the reading analysis.

**How to apply:** anything run lazily from a lookup hook gets a `CleanContextGuard` (it saves everything and resets; `ResetContext` is private since open-bugs #83, where three callers had paired it with a light guard). `ResetContext` keeps the stage, `CompTimeResult` and the LLVM generator. Related: [[sup-attach-fixed-point]].
