---
name: should-fail-checks-error-type
description: "SPP_TEST_SHOULD_FAIL_SEMANTIC catches only the named error type; any other error fails the test"
updated: 2026-12-12
---

`SPP_TEST_SHOULD_FAIL_SEMANTIC(group, name, error, code)` (and its `_NO_MAIN` / `_AT` forms) expands to
`spp_test::ExpectSemanticError<spp::analyse::errors::error>` (`tests/compiler/test_macros.hpp`): `error` is the macro
parameter, so the template argument is the named error type, and only that type (or a type derived from it) is
caught. Any other error fails the test with "Expected <error>, but a different error was thrown"; no error fails it
with "but nothing was thrown". The error blocks' locations are then checked (`CheckErrorLocations`, and the underline
for `_AT`).

**Why:** an earlier note (2026-12-08) said the error argument was only printed, misreading `errors::error` as a type
named `error`. On 2026-12-12 a fail test expecting SppTypeMismatchError failed because the program raised E2 (a borrow comp parameter) first.

**How to apply:** a green fail test does prove that its intended error was raised. A red one may mean the program now
raises an earlier, unrelated error: read the "different error was thrown" text in the log.
