#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_definition_within_class,
  SppRecursiveTypeError, R"(
  cls A {
    a: A
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_definition_between_classes,
  SppRecursiveTypeError, R"(
  cls A {
    a: B
  }

  cls B {
    a: A
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_definition_between_three_classes,
  SppRecursiveTypeError, R"(
  cls A {
    a: B
  }

  cls B {
    a: C
  }

  cls C {
    a: A
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_duplicate_class_name,
  SppIdentifierDuplicateError, R"(
  cls A {
    a: Str
  }

  cls A {
    b: Str
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_regular_class_definition, R"(
  cls A {
    a: B
  }

  cls B {
    a: Str
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_self_reference_via_heap_indirection, R"(
  cls A {
    a: Vec[A]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_empty_class, R"(
  cls A { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_type_generic_class_definition, R"(
  cls A[T] {
    a: T
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_comp_generic_class_definition, R"(
  cls A[T, cmp n: USize] {
    a: USize = n
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_visibility_annotation, R"(
  !public
  cls A {
    a: Str
  }
)");

// "IsTypeRecursive" only follows class attributes, so a type that holds itself by value through anything else - a
// generic of its own, a tuple, an array, another class's generic, a variant - is not caught. The first four overflow
// the stack later on; the variant lowers to a zero-byte payload.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_type_through_its_own_generic,
  SppRecursiveTypeError, R"(
  cls RecA[T] { !public a: RecA[T] }

  fun f(x: RecA[S32]) -> Void { std::mem::ops::drop(x) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_type_through_a_tuple,
  SppRecursiveTypeError, R"(
  cls RecB { !public a: (S32, RecB) }

  fun f(x: RecB) -> Void { std::mem::ops::drop(x) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_type_through_an_array,
  SppRecursiveTypeError, R"(
  cls RecC { !public a: Arr[RecC, 2_uz] }

  fun f(x: RecC) -> Void { std::mem::ops::drop(x) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_type_through_a_generic_wrapper,
  SppRecursiveTypeError, R"(
  cls RecWrap[T] { !public w: T }
  cls RecD { !public a: RecWrap[RecD] }

  fun f(x: RecD) -> Void { std::mem::ops::drop(x) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_type_through_a_variant,
  SppRecursiveTypeError, R"(
  cls RecE { !public a: RecE or S32 }

  fun f(x: RecE) -> Void { std::mem::ops::drop(x) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_type_through_an_option,
  SppRecursiveTypeError, R"(
  cls RecF { !public a: Opt[RecF] }

  fun f(x: RecF) -> Void {
    let RecF(a) = x
    std::mem::ops::drop(a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_recursive_type_through_a_vector, R"(
  cls RecG { !public a: Vec[RecG] }

  fun f(x: RecG) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_definition_through_self,
  SppRecursiveTypeError, R"(
  cls Node {
    !public next: Self
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_recursive_type_measured_in_a_signature,
  SppRecursiveTypeError, R"(
  cls Sized[cmp n: S32] { }
  fun f(s: Sized[measure()]) -> Void { }

  cmp fun measure() -> S32 {
    let size = std::mem::ops::size_of[A]()
    ret 4_s32
  }

  cls A { !public b: Opt[B] }
  cls B { !public a: A }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_pointer_to_itself_measured_in_a_signature, R"(
  cls Sized[cmp n: S32] { }
  fun f(s: Sized[measure()]) -> Void { }

  cmp fun measure() -> S32 {
    let size = std::mem::ops::size_of[A]()
    ret 4_s32
  }

  cls A { !public next: Opt[Single[A]] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_duplicate_attribute_read_in_a_signature,
  SppIdentifierDuplicateError, R"(
  cls Sized[cmp n: S32] { }
  fun f(s: Sized[read()]) -> Void { }

  cmp fun read() -> S32 {
    let a = A(x=4_s32)
    ret 4_s32
  }

  cls A {
    !public x: S32
    !public x: S32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_swapped_parameters_above_the_class, R"(
  sup [T, cmp n: USize, cmp m: USize] Grid[T, n, m] {
    !public fun flip(&self, out: Arr[Arr[T, n], m]) -> Grid[T, m, n] {
      ret Grid[T, m, n](rows=out)
    }
  }

  cls Grid[T, cmp n: USize, cmp m: USize] {
    !public rows: Arr[Arr[T, m], n]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_swapped_parameters_in_its_own_attribute, R"(
  sup [T, cmp n: USize, cmp m: USize] Grid[T, n, m] {
    !public fun flip(&self, out: Arr[Arr[T, n], m]) -> Grid[T, m, n] {
      ret Grid[T, m, n](flipped=None, rows=out)
    }
  }

  cls Grid[T, cmp n: USize, cmp m: USize] {
    !public flipped: Opt[Single[Grid[T, m, n]]]
    !public rows: Arr[Arr[T, m], n]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  ClassPrototypeAst,
  test_valid_swapped_parameters_in_another_class_above, R"(
  cls Holder[T, cmp a: USize, cmp b: USize] { !public grid: Grid[T, b, a] }

  sup [T, cmp a: USize, cmp b: USize] Holder[T, a, b] {
    !public fun make(rows: Arr[Arr[T, a], b]) -> Holder[T, a, b] {
      ret Holder[T, a, b](grid=Grid[T, b, a](rows=rows))
    }
  }

  cls Grid[T, cmp n: USize, cmp m: USize] {
    !public rows: Arr[Arr[T, m], n]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_attribute_type_from_the_size_of_its_class,
  SppCompTimeConstantError, R"(
  cls Sized[cmp n: USize] { }
  cls A { !public b: Sized[measure()] }

  cmp fun measure() -> USize {
    ret std::mem::ops::size_of[A]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_attribute_type_from_a_value_of_its_class,
  SppCompTimeConstantError, R"(
  cls Sized[cmp n: U32] { }
  cls A {
    !public c: U32
    !public b: Sized[measure()]
  }

  cmp fun measure() -> U32 {
    let a = A(c=4_u32)
    ret a.c
  }
)");

// Typing the closure's body reads the attribute being worked out, which was a
// crash (a value whose type has no symbol).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  ClassPrototypeAst,
  test_invalid_attribute_type_read_by_a_closure_it_needs,
  SppCompTimeConstantError, R"(
  cls Bx[T, cmp n: U32] { !public a: T }
  cls A { !public b: Bx[U32, big()] }
  cmp fun big() -> U32 {
    let f = |a: &A| a.b.a
    ret 4_u32
  }
)");
