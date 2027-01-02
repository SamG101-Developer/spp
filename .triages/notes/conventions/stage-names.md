---
name: stage-names
description: The stages are named, not numbered, since 2026-12-30 (M.8f); this gives the name each old number has in older notes, commits, changelogs and docs
updated: 2026-12-30
---

A stage has a name and no number: `PreProcess`, `DeclareNames`, `Analyse`, `CheckMemory`, `Monomorphise`, `PreCodeGen`,
`CodeGen`. In prose: pre-processing, declaring names, analysis, the memory check, monomorphisation, pre-codegen, code
generation. `CompilerBoot::Declare` is more than the nodes' `DeclareNames`: it also applies annotations, files the `sup`
blocks and works out their headers.

Commits, changelogs, and anything a note says of a date before then use the numbers:

| Then | Now |
|---|---|
| Stage 1 `Stage1_PreProcess` | `PreProcess` |
| Stage 2 `Stage2_GenTopLvlScopes` | `DeclareNames`; `CompilerBoot::Declare` |
| Stage 3 `Stage3_GenTopLvlAliases` | gone: an alias is read when first looked up (`QueryWritten`, `QueryTarget`) |
| Stage 4 `Stage4_QualifyTypes`, later `Stage4_ResolveDeclarations` | gone: types are worked out by what reads them |
| Stage 5 `Stage5_LoadSupScopes` | gone: `sup` headers (`QueryHeader`), fields (`QueryFields`) |
| Stage 5.5 (attaching `sup` scopes) | gone: attached when a type's super scopes are first read |
| Stage 6 `Stage6_PreAnalyseSemantics` | gone: signatures (`QuerySignature`) |
| Stage 7 `Stage7_AnalyseSemantics` | `Analyse` |
| Stage 8 `Stage8_CheckMemory` | `CheckMemory` |
| Stage 9 `Stage9_CompTimeResolve` | gone as a stage: `QueryCompTime` ([[stage-9-walk-removed]]) |
| Stage 9.5 `Stage9_5_Monomorphise` | `Monomorphise` |
| Stage 10 `Stage10_PreCodeGen` | `PreCodeGen` |
| Stage 11 `Stage11_CodeGen` | `CodeGen` |

**Why:** with stages 3 to 6 gone the numbers had holes, and said nothing.

**How to apply:** name a stage in new code and comments. What is worked out on demand is not a stage ([[query-names]]).
