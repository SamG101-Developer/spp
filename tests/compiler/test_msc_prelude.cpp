#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_zero_type_annotation_without_an_import, R"(
  !zero_type
  cls Marker { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_abstract_method_annotation_without_an_import, R"(
  cls A { }

  sup A {
    !abstract_method
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_virtual_method_annotation_without_an_import, R"(
  cls A { }

  sup A {
    !virtual_method
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_ffi_annotation_without_an_import, R"(
  !ffi(symbol="zz_absent")
  fun g(a: S32) -> S32 { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_visibility_annotations_without_an_import, R"(
  !public
  cls A { }

  !private
  cls B { }

  !protected
  cls C { }

  !package
  cls D { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_test_annotation_without_an_import, R"(
  !test
  fun a_unit_test() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestPrelude,
  test_valid_prelude_types_without_an_import, R"(
  fun f(a: Vec[S32], b: Opt[Str], c: Bool) -> Void {
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_reimport_of_a_prelude_annotation_zero_type,
  SppIdentifierDuplicateError, R"(
  use std::annotations::zero_type

  !zero_type
  cls Marker { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_reimport_of_a_prelude_annotation_abstract_method,
  SppIdentifierDuplicateError, R"(
  use std::annotations::abstract_method
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_reimport_of_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  use std::vector::Vec
)");

// A type declared over a prelude name is not a shadowing, as a comptime variable's would be: it is a redefinition,
// reported on the declaration alone (the prelude's is not written by the author).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_class_declared_over_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  cls Vec { }
)");

// An alias declared over a prelude name is the same redefinition. Its target
// being a generic instance used to ICE first ("an instance keyed before the
// precompiled templates are recorded"): the prelude's own "Vec" alias checked
// its new name for a borrow by resolving it, which found the author's alias and
// keyed its target as names were declared.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_alias_of_an_instance_declared_over_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  cls Box[T] { }

  type Vec = Box[S32]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestPrelude,
  test_invalid_alias_declared_over_a_prelude_type,
  SppIdentifierDuplicateError, R"(
  type Vec = Str
)");
