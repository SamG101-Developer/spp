#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_duplicate_identifier,
  SppIdentifierDuplicateError, R"(
  cls A {
    a: Str
    a: Str
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  cls A {
    a: &mut Str
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  cls A {
    a: &Str
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_from_generic_substitution, R"(
  cls A[T] {
    a: T
  }

  fun f() -> Void {
    let a = A[Str]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_convention_mut_from_generic_substitution,
  SppSecondClassBorrowViolationError, R"(
  cls A[T] {
    a: T
  }

  fun f() -> Void {
    let a = A[&mut Str]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_convention_ref_from_generic_substitution,
  SppSecondClassBorrowViolationError, R"(
  cls A[T] {
    a: T
  }

  fun f() -> Void {
    let a = A[&Str]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_attributes, R"(
  cls A {
    a: Str
    b: Str
  }

  cls B {
    a: Str
    b: Str
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_attributes_with_super_class, R"(
  cls A {
    a: Str
  }

  cls B {
    b: Str
  }

  cls C { }
  sup C ext A {}
  sup C ext B {}
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_default_value,
  SppTypeMismatchError, R"(
  cls A {
    a: Str = 1
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_default_value, R"(
  cls A {
    a: Bool = false
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_unknown_type,
  SppIdentifierUnknownError, R"(
  cls A {
    a: Unknown
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_unknown_namespaced_type,
  SppIdentifierUnknownError, R"(
  cls A {
    a: std::Unknown
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_visibility_annotations, R"(
  cls A {
    !public a: Str
    !private b: Str
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_default_value_function_call, R"(
  cls A {
    a: Str = Str::from("Hello")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_default_value_variant, R"(
  cls A {
    a: Opt[Str] = None
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_default_value_variant_not_member,
  SppTypeMismatchError, R"(
  cls A {
    a: Opt[Str] = true
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_case_default, R"(
  cls A {
    a: S32 = case true { 1_s32 } else { 2_s32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_is_default, R"(
  fun g() -> Str or Bool { ret false }
  cls A {
    a: Bool = g() is Str(..)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_ret_in_a_scope_default,
  SppInvalidDefaultValueError, R"(
  cls A {
    a: S32 = { ret 1_s32 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_scope_default, R"(
  cls A {
    a: S32 = {
      let x = 1_s32
      x + 1_s32
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_closure_default, R"(
  cls A {
    a: FunRef[(S32,), S32] = |x: S32| { ret x }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_scope_default_on_a_constructed_class, R"(
  fun f() -> Void {
    let y = A()
  }

  cls A {
    !public
    a: S32 = {
      let x = 1_s32
      x
    }
  }
)");

// Reported as the class's own error, though the initializer above it is analysed first.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_early_return_default_on_a_constructed_class,
  SppInvalidDefaultValueError, R"(
  fun g() -> Opt[S32] { ret Some(val=1_s32) }

  fun f() -> Void {
    let y = A()
  }

  cls A {
    !public
    a: S32 = g()?
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_scoped_default_naming_generics, R"(
  cls A[T, cmp n: S32] {
    !public a: S32 = {
      let y = n
      y + 1_s32
    }
    !public b: Vec[T] = {
      let v = Vec[T]::new()
      v
    }
  }

  fun f() -> Void {
    let x = A[Bool, 1]()
    let y = A[S32, 2]()
  }
)");

// An attribute naming a doubling instance of its own class grows faster than the depth limit catches it: bounded by
// its size ("SpelledSizeOf"). It ran until memory was exhausted.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassAttributeAst,
  test_invalid_attribute_doubling_instantiation,
  SppGenericInstantiationDepthError, R"(
  cls Box[T] {
    !public next: Opt[Box[(T, T)]]
  }

  fun f() -> Void {
    let b = Box[S32](next=None())
  }
)");

// A type inferred from a value that has to be worked out. The signature reads
// the attributes while it holds its own values back, whichever is first.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_type_inferred_from_a_call_read_by_a_signature_first, R"(
  cls Ty[T, cmp n: T] { !public a: T }
  cmp fun dbl(a: U32) -> U32 { ret a + a }
  fun f(c: &C) -> U32 { ret c.b.a }
  cls C { !public b: Ty[n=dbl(2_u32)] }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_type_inferred_from_an_associated_constant, R"(
  cls Ty[T, cmp n: T] { !public a: T }
  cls C { !public b: Ty[n=K::k] }
  cls K { }
  sup K { !public cmp k: U32 = 3_u32 }
  fun f(c: &C) -> U32 { ret c.b.a }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_type_inferred_from_a_call_through_an_alias, R"(
  cls Ty[T, cmp n: T] { !public a: T }
  cmp fun dbl(a: U32) -> U32 { ret a + a }
  type L = Ty[n=dbl(2_u32)]
  cls C { !public l: L }
  fun f(c: &C) -> U32 { ret c.l.a }
)");

// The call chooses between overloads, one taking the class being worked out.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  test_valid_value_from_an_overload_beside_one_taking_the_class, R"(
  cls Bx[T, cmp n: U32] { !public a: T }
  cmp fun f(c: &C) -> U32 { ret 1_u32 }
  cmp fun f(c: U32) -> U32 { ret c }
  cls C { !public b: Bx[U8, f(1_u32)] }
)");

// Todo: a "sup" header or a signature is read before a value can be, and one a
//  type has to be inferred from is not put off (open bug 139).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassAttributeAst,
  DISABLED_test_valid_type_inferred_from_a_call_in_a_signature, R"(
  cls Ty[T, cmp n: T] { !public a: T }
  cmp fun dbl(a: U32) -> U32 { ret a + a }
  fun f(c: &Ty[n=dbl(2_u32)]) -> U32 { ret c.a }
)");
