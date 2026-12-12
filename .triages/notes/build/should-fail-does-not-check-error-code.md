---
name: should-fail-does-not-check-error-code
description: "SPP_TEST_SHOULD_FAIL_SEMANTIC passes on any semantic error: the error argument is only printed, never compared"
updated: 2026-12-08
---

`SPP_TEST_SHOULD_FAIL_SEMANTIC(group, name, error, code)` (and its `_NO_MAIN` / `_AT` forms) calls
`spp_test::ExpectSemanticError<spp::analyse::errors::error>` (`tests/compiler/test_macros.hpp`), which catches the base
error type and checks only the error blocks' locations (`CheckErrorLocations`, plus the underline for `_AT`). The
`error` argument is stringified into the failure message and nothing else. So a fail test whose program starts raising a
different error - an unrelated E1 instead of the intended E111 - still passes.

**Why:** found 2026-12-08 while working out what a fork-server client must send back for the incremental-compilation
suite track (`docs_open/incremental-compilation.md`, "Verifying it"); a divergence that changes which error is raised
would pass silently in both modes.

**How to apply:** a green fail test proves only that *some* semantic error was raised. When a change could swap one
error for another, check the error text (run the test and read the log) rather than trusting the pass. Making the
macro compare the code is a known gap, not yet done.
