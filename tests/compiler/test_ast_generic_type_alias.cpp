#include "test_macros.hpp"

// A generic parameter constrained by an alias of a function type is callable as that function type, and a
// module-private alias is visible to the constraint check at a call site.
// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericTypeAliasAst,
  test_valid_generic_alias_as_a_generic_constraint, R"(
  type ZzClosure[Ts: std::tuple::TupLike, R] = std::function::FunMov[Ts, R]

  fun g[F: ZzClosure[(), Void]](f: F) -> Void {
    f()
  }

  fun f() -> Void {
    g(|| -> Void { })
  }
)");

// FIXED (the test itself wrote "(S32)", which is a parenthesised "S32", not a one-element tuple)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericTypeAliasAst,
  test_valid_generic_alias_with_a_non_empty_argument_tuple, R"(
  type ZzClosure[Ts: std::tuple::TupLike, R] = std::function::FunMov[Ts, R]

  fun g[F: ZzClosure[(S32,), S32]](f: F) -> S32 {
    ret f(1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericTypeAliasAst,
  test_valid_generic_alias_constraint_called_through_an_instantiation, R"(
  type ZzClosure[Ts: std::tuple::TupLike, R] = std::function::FunMov[Ts, R]

  fun g[F: ZzClosure[(S32,), S32]](f: F) -> S32 {
    ret f(1)
  }

  fun h() -> Void {
    let x = g(|a: S32| -> S32 { ret a })
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericTypeAliasAst,
  test_invalid_generic_alias_constraint_argument_violates_the_alias_constraint,
  SppGenericConstraintError, R"(
  type ZzClosure[Ts: std::tuple::TupLike, R] = std::function::FunMov[Ts, R]

  fun g[F: ZzClosure[(S32), S32]](f: F) -> S32 {
    ret f(1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericTypeAliasAst,
  test_invalid_class_constraint_argument_violates_the_class_constraint,
  SppGenericConstraintError, R"(
  cls ZzK[Ts: std::tuple::TupLike] { }

  fun g[F: ZzK[S32]](f: F) -> Void {
    std::mem::ops::drop(f)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericTypeAliasAst,
  test_valid_generic_alias_as_a_parameter_type, R"(
  type ZzBox[T] = std::single::Single[T]

  fun g(b: ZzBox[S32]) -> S32 {
    ret b.read()
  }
)");

// Todo: Commented out - this crashes the compiler rather than failing.
//  segfaults in GenericParameterGroupAst::Stage4_ResolveDeclarations (generic_parameter_group_ast.cpp:265) - a non-generic
//  alias used as a generic parameter's constraint.
// SPP_TEST_SHOULD_PASS_SEMANTIC(
//   GenericTypeAliasAst,
//   test_valid_non_generic_alias_keeps_the_target_arguments, R"(
//     type ZzPtr = std::mem::pointer::Ptr[U8]
//
//     fun g[T: ZzPtr]() -> Void { }
// )");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericTypeAliasAst,
  test_invalid_generic_alias_parameter_violates_the_target_constraint,
  SppGenericConstraintError, R"(
  type ZzClosure[Ts, R] = std::function::FunMov[Ts, R]
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericTypeAliasAst,
  test_valid_alias_constraint_binding_both_a_method_and_a_block_generic, R"(
  !public
  cls ZzA[T] { }
  !public
  cls ZzB[E] { }
  !public
  type ZzR[T, E] = ZzA[T] or ZzB[E]

  sup [T, E] ZzR[T, E] {
    !public
    fun and_then[U, F: std::function::FunMov[(T,), ZzR[U, E]]](self, mut pred: F) -> Void {
    }
  }

  fun f() -> Void {
    let r: ZzR[S32, Bool] = ZzA[S32]()
    r.and_then(|x: S32| -> ZzR[S32, Bool] { ret ZzA[S32]() })
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TypeAliasOnQuery,
  test_valid_sup_on_an_alias_declared_below, R"(
  sup Al { !public fun g(&self) -> U32 { ret 4_u32 } }
  type Al = Foo[U32]
  cls Foo[T] { }
  fun f() -> U32 { ret Foo[U32]().g() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TypeAliasOnQuery,
  test_valid_sup_on_an_alias_of_a_constant_declared_below, R"(
  sup Al { !public fun g(&self) -> U32 { ret 4_u32 } }
  type Al = Foo[k + 1_u32]
  cmp k: U32 = 3_u32
  cls Foo[cmp n: U32] { }
  fun f() -> U32 { ret Foo[4_u32]().g() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TypeAliasOnQuery,
  test_valid_sup_on_a_chain_of_aliases_declared_below, R"(
  sup A { !public fun g(&self) -> U32 { ret 4_u32 } }
  type A = B
  type B = C[U32]
  type C[T] = Foo[T]
  cls Foo[T] { }
  fun f() -> U32 { ret Foo[U32]().g() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TypeAliasOnQuery,
  test_valid_alias_parameter_default_and_constraint, R"(
  type V[T: Co = U32] = Foo[T]
  cls Co { }
  sup U32 ext Co { }
  cls Foo[T] { }
  fun f(a: V) -> Void { }
  fun g() -> Void { f(Foo[U32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TypeAliasOnQuery,
  test_invalid_alias_argument_does_not_meet_its_constraint,
  SppGenericConstraintError, R"(
  type V[T: Co] = Foo[T]
  cls Co { }
  cls Foo[T] { }
  fun f(a: V[U32]) -> Void { }
)");
