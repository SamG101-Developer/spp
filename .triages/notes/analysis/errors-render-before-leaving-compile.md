---
name: errors-render-before-leaving-compile
description: "An error renders on first `what()` from formatters its compile owns; one escaping a held compile must be rendered first, as SPP_TEARDOWN builds free the compile while it unwinds"
updated: 2026-12-09
---

`AbstractError::what()` renders `FinalMessage` on first use (`_Render`), through `ErrorFormatter*`s the `Compiler`
owns, so the many errors caught and dropped during overload resolution never pay for a message. Since `fb11de59`
(2026-11-25) a compile is held by `HeldCompile` (`cli.cpp`), whose `ParkCompile` deleter keeps it until the next
compile in Release builds but deletes it at once under `SPP_TEARDOWN` (Debug, sanitizers, coverage). An error thrown
out of a held compile is therefore caught after its compile is gone in those builds, and a late `what()` reads freed
formatters: a segfault or abort in `ErrorFormatter::_LocateRawPos`, which failed every `test_invalid_*` in the
post-merge coverage lane on 2026-12-08 while Release lanes passed.

**Why:** the parked compile hides the dangling read in every build PRs run, so the first sign is a teardown lane.

**How to apply:** where an error can leave the scope that holds a compile, render it there before rethrowing
(`RunCppGoogleTest` catches `AbstractError`, calls `what()`, rethrows). `CompileReportingErrors` reports inside the
scope; the Debug CLI path has no catcher above it, so an uncaught error terminates at the throw with the compile
alive. `TestCompileIsolation.test_escaping_error_is_rendered_before_its_compile_is_let_go` checks `FinalMessage` is
set as the error leaves (via `rejected_error_message`), which fails in Release too if the render is dropped.
