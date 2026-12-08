#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_calling_with_cmp_integer, R"(
  fun v[cmp n: U64]() -> Bool {
    ret true
  }

  fun g() -> Void {
    let mut x = v[1_u64]()
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_indexing_vector_of_callables, R"(
  fun g() -> Void {
    let v = Vec[FunRef[(), Str]]()
    let mut x = (v[1_uz])()
    std::mem::ops::drop(x)
    x = Str::from("hello")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_tuple_literal_on_new_line_is_not_a_call, R"(
  fun g() -> Void {
    let mut x = {
      let a = 1
      (a, 9)
    }
    x = (2, 3)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_array_literal_on_new_line_is_not_an_index, R"(
  fun g() -> Void {
    let mut x = {
      let a = 1
      [a]
    }
    x = [2]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_call_arguments_span_lines, R"(
  fun v(a: S32, b: S32) -> S32 {
    ret a
  }

  fun g() -> Void {
    let mut x = v(
      1,
      2)
    x = 3
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_member_access_on_new_line, R"(
  cls Foo { }

  sup Foo {
    !public fun bar(&self) -> S32 { ret 1 }
  }

  fun g() -> Void {
    let foo = Foo()
    let mut x = foo
      .bar()
    x = 2
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_index_on_new_line_is_a_new_statement, R"(
  fun g() -> Void {
    let mut x = 1
    std::mem::ops::drop([x])
    x = 2
  }
)");

// Todo: should really be an unknown identifier error but due
//  to how func sigs are resolved it'll throw a "no valid
//  signatures error", with 0 suggested alternatives.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNonAmbiguousParse,
  test_invalid_sibling_method_called_without_self,
  SppFunctionCallNoValidSignaturesError, R"(
  cls T { }

  sup T {
    fun helper(&self) -> Void { }

    fun caller(&self) -> Void {
      helper()
    }
  }
)");

// A call or an index does not take a line break before it: "(" or "[" starting a line starts a statement of its own,
// after any postfix chain ("f(x)", "a.b(x)", "T::f(x)") as after a name. The empty separator between postfix operators
// once skipped the break, so "id(5)" then "(5)" read as "id(5)(5)".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_parenthesised_statement_after_a_call_on_the_line_before, R"(
  fun id(x: U32) -> U32 { ret x }

  fun f() -> Void {
    let t = id(5_u32)
    (|caps t| t)()
    let k = 1_u32
    let u = k.add(1_u32)
    (5_u32)
    let v = U32::from(5_u8)
    (|caps v| v)()
  }
)");

// A member access may still start the next line, continuing the chain ("." is no statement's start).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNonAmbiguousParse,
  test_valid_method_chain_across_lines, R"(
  fun f() -> U32 {
    let x = 1_u32
    ret x
      .add(1_u32)
      .add(2_u32)
  }
)");
