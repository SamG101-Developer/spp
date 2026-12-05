---
name: ir-emission-lives-in-codegen
description: "IR is emitted only from codegen modules (and AST Stage11 methods); analyse/ plans, codegen/ emits"
updated: 2026-12-05
---

Code that builds IR (an `IRBuilder` call, an alloca, a `Stage11_CodeGen` call) lives in a `codegen/` module or in an
AST's own `Stage10`/`Stage11` method, never in `analyse/`. Analysis decides what is to be done (a `case`'s
`pattern_solver::MatchPlan`, a destructure's hidden temporary, which overload); codegen emits it (`codegen/llvm_case`).
`analyse/` may import from codegen only:
- `llvm_size` (`SizeOf`/`AlignOf`/`ShapeOf`), for comptime `size_of` and layout questions analysis must answer;
- `llvm_target`, for the target's data layout;
- `llvm_sym_info`, the `LlvmInfo` slot each symbol carries for codegen.

`llvm::APInt`/`APFloat` in analysis are comptime arithmetic, not IR.

**Why:** codegen-simplify 3.5 (2026-12-05) found `case_utils` and `destructure_utils` emitting IR for `case` and
destructuring, and `scope_manager.ixx` importing `llvm_ctx` it never used. They moved to `codegen/llvm_case`, and
the analysis files lost every codegen import. A survey of `analyse/` found nothing else.

**How to apply:** a helper that takes a `LlvmCtx` or returns a `llvm::Value*` goes in a codegen module, with a
`covers` entry ([[every-codegen-part-has-a-benchmark]]). If it needs an analysis-only helper, export that from the
analysis module (as `destructure_utils::DeclareDestructureTemp` was). One exception remains: the GenOnce E104
("finishes without yielding") is raised in `RetStatementAst::Stage11_CodeGen`, as stage 7 cannot see reachability.
