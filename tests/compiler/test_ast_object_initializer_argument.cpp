#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_unnamed_argument_1,
  SppObjectInitializerInvalidArgumentError, R"(
  cls Foo {
    !public a: std::number::S32
  }

  fun f() -> std::void::Void {
    let foo = Foo(123)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_unnamed_argument_2,
  SppObjectInitializerInvalidArgumentError, R"(
  cls Foo[T] {
    !public a: T
  }

  fun f() -> std::void::Void {
    let foo = Foo(123)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_named_argument_expression_type,
  SppInvalidPrimaryExpressionError, R"(
  cls Foo {
    !public a: std::number::S32
  }

  fun f() -> std::void::Void {
    let foo = Foo(a=std::number::S32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_named_argument_type_mismatch,
  SppTypeMismatchError, R"(
  cls Foo {
    !public a: std::number::S32
  }

  fun f() -> std::void::Void {
    let foo = Foo(a=true)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_invalid_argument_name,
  SppArgumentNameInvalidError, R"(
  cls Foo {
    !public a: std::number::S32
  }

  fun f() -> std::void::Void {
    let foo = Foo(b=1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_duplicate_argument,
  SppIdentifierDuplicateError, R"(
  cls Foo {
    !public a: std::number::S32
  }

  fun f() -> std::void::Void {
    let foo = Foo(a=1, a=2)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_multiple_autofill_arguments,
  SppObjectInitializerMultipleAutofillArgumentsError, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(x: Foo, y: Foo) -> std::void::Void {
    let foo = Foo(..x, ..y)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_autofill_type_mismatch,
  SppTypeMismatchError, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  cls Bar {
    !public a: std::number::S32
  }

  fun f(bar: Bar) -> std::void::Void {
    let foo = Foo(..bar)
  }
)");

// An attribute is named once, by keyword ("a=1") or by shorthand ("a").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_duplicate_shorthand_and_keyword,
  SppIdentifierDuplicateError, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(a: S32) -> std::void::Void {
    let foo = Foo(a, a=2, b=3)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_duplicate_keyword_and_shorthand,
  SppIdentifierDuplicateError, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(a: S32) -> std::void::Void {
    let foo = Foo(a=2, a, b=3)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_duplicate_shorthand,
  SppIdentifierDuplicateError, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(a: S32) -> std::void::Void {
    let foo = Foo(a, a, b=3)
  }
)");

// What fills the rest is a "Foo", not something a "Foo" could be given to.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_autofill_from_a_variant,
  SppTypeMismatchError, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(other: Foo or Bool) -> std::void::Void {
    let foo = Foo(a=1, ..other)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_invalid_object_initializer_autofill_from_a_wider_generic_argument,
  SppTypeMismatchError, R"(
  cls Box2[T] {
    !public a: T
    !public b: std::number::S32
  }

  fun f(other: Box2[Opt[S32]]) -> std::void::Void {
    let foo = Box2[Some[S32]](b=1, ..other)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_valid_object_initializer_autofill_from_a_narrowed_variant, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(other: Foo or Bool) -> std::void::Void {
    case other of {
      is Foo(..) { let foo = Foo(a=1, ..other) }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_valid_object_initializer_shorthand_and_autofill_arguments, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(a: S32, other: Foo) -> std::void::Void {
    let foo = Foo(a, ..other)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_valid_object_initializer_named_argument, R"(
  cls Foo {
    !public a: std::number::S32
  }

  fun f() -> std::void::Void {
    let foo = Foo(a=1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_valid_object_initializer_shorthand_argument, R"(
  cls Foo {
    !public a: std::number::S32
  }

  fun f() -> std::void::Void {
    let a = 1
    let foo = Foo(a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerArgumentAst,
  test_valid_object_initializer_autofill_argument, R"(
  cls Foo {
    !public a: std::number::S32
    !public b: std::number::S32
  }

  fun f(other: Foo) -> std::void::Void {
    let foo = Foo(a=1, ..other)
  }
)");
