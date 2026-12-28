#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_private_type_member_diff_ctx_same_mod,
  SppAccessViolationError, R"(
  cls A {
    !private a: Str
  }

  fun function(a: A) -> Void {
    let x = a.a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_private_type_member_diff_ctx_diff_module,
  SppAccessViolationError, R"(
  fun function(a: std::char::Char) -> Void {
    let x = a.inner
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_private_type_member_same_ctx_diff_module,
  SppAccessViolationError, R"(
  sup std::char::Char {
    fun function(&self) -> Void {
      let x = self.inner
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_access_private_type_member_same_ctx_same_module, R"(
  cls A {
    !private a: Str
  }

  sup A {
    fun function(&self) -> Str {
      ret self.a.clone()
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_private_module_member,
  SppAccessViolationError, R"(
  fun f() -> Void {
    let mut state = 1_u64
    let x = std::random::splitmix64(&mut state)
    std::mem::ops::drop(x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_access_protected_type_member_extended_ctx_same_module, R"(
  cls A {
    !protected a: Str
  }

  sup A {
    !virtual_method
    fun function(&self) -> Str {
      ret Str::from("")
    }
  }

  cls B { }

  sup B ext A {
    fun function(&self) -> Str {
      ret self.a.clone()
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_different_accessors_on_overload,
  SppFunctionOverloadVisibilityMismatchError, R"(
  !package fun function(a: U32) -> Void { }
  !private fun function(a: U16) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_unannotated_overload_before_a_public_one,
  SppFunctionOverloadVisibilityMismatchError, R"(
  fun function(a: U32) -> Void { }
  !public fun function(a: U16) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_unannotated_overload_after_a_public_one,
  SppFunctionOverloadVisibilityMismatchError, R"(
  !public fun function(a: U32) -> Void { }
  fun function(a: U16) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_unannotated_method_overload,
  SppFunctionOverloadVisibilityMismatchError, R"(
  cls A { }
  sup A {
    !public fun function(&self, a: U32) -> Void { }
    fun function(&self, a: U16) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_unannotated_overload_beside_a_private_one, R"(
  fun function(a: U32) -> Void { }
  !private fun function(a: U16) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_access_public_type_member_diff_ctx_same_mod, R"(
  cls A {
    !public a: Str
  }

  fun function(a: A) -> Str {
    ret a.a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_protected_type_member_diff_ctx_same_mod,
  SppAccessViolationError, R"(
  cls A {
    !protected a: Str
  }

  fun function(a: A) -> Str {
    ret a.a
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_access_protected_type_member_same_ctx_same_module, R"(
  cls A {
    !protected a: Str
  }

  sup A {
    fun function(&self) -> Str {
      ret self.a.clone()
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_private_method_diff_ctx_same_mod,
  SppAccessViolationError, R"(
  cls A { }

  sup A {
    !private
    fun secret(&self) -> Void { }
  }

  fun function(a: A) -> Void {
    a.secret()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_package_module_member,
  SppAccessViolationError, R"(
  fun f() -> Void {
    let r = std::format::radix_of(0_u8)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_access_public_module_member, R"(
  fun f(x: Str) -> Void {
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_private_nested_type_diff_ctx_same_module,
  SppAccessViolationError, R"(
  cls Holder { }

  sup Holder {
    !private type Inner = Bool
  }

  fun f() -> Void {
    let x: Holder::Inner = true
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_access_private_nested_type_same_ctx_same_module, R"(
  cls Holder { }

  sup Holder {
    !private type Inner = Bool

    fun f(&self) -> Void {
      let x: Inner = true
      let y: Holder::Inner = false
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  test_valid_visibility_access_protected_nested_type_extended_ctx_same_module, R"(
  cls A { }

  sup A {
    !protected type Inner = Bool
  }

  cls B { }

  sup B ext A { }

  sup B {
    fun f(&self) -> Void {
      let x: A::Inner = true
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_visibility_access_protected_nested_type_diff_ctx_same_module,
  SppAccessViolationError, R"(
  cls A { }

  sup A {
    !protected type Inner = Bool
  }

  fun f() -> Void {
    let x: A::Inner = true
  }
)");

// Todo: red - a private generic class as a std generic argument is reported as accessed from std (E83, at
// vector.spp "use std::cast::From"); a private non-generic class is fine.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestVisibilityGenericArgument,
  test_valid_private_generic_class_as_a_std_generic_argument, R"(
  cls Box[T] { !public v: T }
  fun f() -> Void {
    let v = Vec[Box[S32]]::new()
  }
)");

// A closure's type has no module of its own, so the member's own one is where it is reported as defined (reporting it
// once crashed the compiler).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestMscVisibility,
  test_invalid_protected_drop_called_on_a_closure,
  SppAccessViolationError, R"(
  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps s| { }
    c.drop()
  }
)");

// Todo: red - the annotation's call is looked for from the class, where
// "public" is the attribute (open bug 113).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestMscVisibility,
  DISABLED_test_valid_public_attribute_named_as_its_annotation, R"(
  cls A {
    !public public: U32
    !public b: U32
  }

  fun f(a: &A) -> U32 { ret a.public + a.b }
)");
