#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestUseStatementAst,
  test_valid_use_statement_reduction,
  R"(
  use std::bignum::bigint::BigInt
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestUseStatementAst,
  test_valid_use_statement_via_prelude_reduction_use_generic_1,
  R"(
  fun f[T](a: Vec[T]) -> Void {
  }
)");

// FIXED (the test itself leaked)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestUseStatementAst,
  test_valid_use_statement_via_prelude_reduction_use_generic_2,
  R"(
  fun f[T, cmp n: USize](a: Arr[T, n]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestUseStatementAst,
  test_valid_use_statement_aliased_name_usable, R"(
  use std::bignum::bigint::BigInt
  fun f(a: BigInt) -> Void {
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_unknown_old_type,
  SppIdentifierUnknownError, R"(
  use std::number::NonExistentType
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_duplicate_of_prelude,
  SppIdentifierDuplicateError, R"(
  use std::boolean::Bool
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_duplicate_explicit,
  SppIdentifierDuplicateError, R"(
  use std::bignum::bigint::BigInt
  use std::bignum::bigint::BigInt
)");

// A "use" takes no annotation but "!cfg": what it imports is always private to
// its module. Its annotations move onto the "type" or "cmp" it is converted to,
// which accepted them as their own.
// "!cfg" decides whether the "use" is compiled at all (the prelude uses it).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestUseStatementAst,
  test_valid_cfg_annotated_use_statement, R"(
  !cfg(pointer_width="64")
  use std::bignum::bigint::BigInt
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_annotated_use_statement_of_a_type,
  SppAnnotationOnUseStatementError, R"(
  !public
  use std::bignum::bigint::BigInt
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_annotated_use_statement_of_a_value,
  SppAnnotationOnUseStatementError, R"(
  !public
  use std::abort::abort
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_with_an_annotation_no_statement_takes,
  SppAnnotationOnUseStatementError, R"(
  !virtual_method
  use std::bignum::bigint::BigInt
)");

// A "use" is not re-exported: what it brings into a module is named from
// where it is defined. "std::vector" imports each of these with a "use".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_of_a_class_another_module_imported,
  SppImportNotExportedError, R"(
  use std::vector::Formatter
)");

// Once raised as a generic parameter not inferred (E72), which hid the
// visibility error: the "use"'s target was resolved before visibility was
// checked.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_of_a_generic_class_another_module_imported,
  SppImportNotExportedError, R"(
  use std::vector::RawBuf
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_of_a_value_another_module_imported,
  SppImportNotExportedError, R"(
  use std::vector::cold
)");

// A path finds the import itself, not what it names, so it is refused whichever
// module is reached first: these once built, and the call crashed when run.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_of_a_constant_another_module_imported,
  SppImportNotExportedError, R"(
  use std::os::env::path_max
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_use_statement_of_a_function_another_module_imported,
  SppImportNotExportedError, R"(
  use std::num::sized_integer::abort
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_path_to_a_constant_another_module_imported,
  SppImportNotExportedError, R"(
  fun f() -> USize { ret std::os::env::path_max }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_call_by_path_of_a_function_another_module_imported,
  SppImportNotExportedError, R"(
  fun f() -> Void { std::hashing::ops::cold_path() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_path_to_a_function_another_module_imported_as_a_value,
  SppImportNotExportedError, R"(
  fun f() -> Void { let g = std::hashing::ops::cold_path }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_annotation_by_path_another_module_imported,
  SppImportNotExportedError, R"(
  !std::vector::cold
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_signature_naming_a_generic_class_another_module_imported,
  SppImportNotExportedError, R"(
  fun f(b: std::vector::RawBuf[S32]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestUseStatementAst,
  test_valid_use_statement_of_a_generic_class_from_its_defining_module, R"(
  use std::mem::raw_buf::RawBuf
)");

// An import is followed when it is first read, which can be above its "use".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_unknown_function_called_above_its_import,
  SppIdentifierUnknownError, R"(
  fun f() -> Void { unknown_function() }
  use std::abort::unknown_function
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_unknown_constant_read_above_its_import,
  SppIdentifierUnknownError, R"(
  cmp n: USize = unknown_constant
  use std::fs::path::unknown_constant
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestUseStatementAst,
  test_invalid_unknown_constant_in_a_signature,
  SppIdentifierUnknownError, R"(
  use std::fs::path::unknown_constant
  fun f(x: Arr[U8, unknown_constant]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestUseStatementAst,
  test_valid_constant_read_above_its_import, R"(
  cmp n: USize = default_precision
  use std::bignum::bigdec::default_precision
)");
