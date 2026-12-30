#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeAst,
  test_invalid_unknown_type,
  SppIdentifierUnknownError, R"(
  fun f() -> Unknown { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeAst,
  test_invalid_unknown_namespaced_type,
  SppIdentifierUnknownError, R"(
  fun f() -> std::Unknown { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeAst,
  test_invalid_type_unknown_namespace,
  SppIdentifierUnknownError, R"(
  fun f() -> test::Type { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeAst,
  test_invalid_type_unknown_namespace_nested,
  SppIdentifierUnknownError, R"(
  fun f() -> std::other::Unknown { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeAst,
  test_invalid_type_unknown_nested_type,
  SppIdentifierUnknownError, R"(
  fun f() -> Void {
    let x: StrView::Type
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeAst,
  test_invalid_type_generic_nested_type,
  SppIdentifierUnknownError, R"(
  fun f[T]() -> Void {
    let x: T::Type
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type, R"(
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_namespaced, R"(
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_shorthand_variant, R"(
  fun f(mut a: Str or Bool) -> Void {
    std::mem::ops::drop(a)
    a = Str::from("hello")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_shorthand_variant_default, R"(
  fun f(a: Str or Bool = Str::from("hello")) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_shorthand_variant_tuple_1, R"(
  fun f(mut a: (Str,)) -> Void {
    std::mem::ops::drop(a)
    a = (Str::from("hello"),)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_shorthand_variant_tuple_n, R"(
  fun f(mut a: (Str, Bool)) -> Void {
    std::mem::ops::drop(a)
    a = (Str::from("hello"), true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_shorthand_variant_tuple_default, R"(
  fun f(a: (Str, Bool) = (Str::from("hello"), true)) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_shorthand_array, R"(
  fun f(mut a: [Bool; 3_uz]) -> Void { a = [false, false, false] }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_shorthand_array_default, R"(
  fun f(a: [Bool; 3_uz] = [false, false, false]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_function_type_with_function_call_1, R"(
  fun f(a: FunRef[(&StrView, &StrView), Bool]) -> Void {
    let mut x = a("hello", "world")
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_type_function_type_with_function_call_2, R"(
  fun f(a: FunRef[(&StrView, &StrView), Bool], b: &StrView, c: &StrView) -> Void {
    let mut x = a(b, c)
    x = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_nested_type, R"(
  cls MyType { }
  sup MyType {
    !public
    type X = Str
  }

  fun f() -> Void {
    let x: MyType::X
    x = Str::from("hello")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_multiple_nested_type, R"(
  cls MyTypeA { }
  cls MyTypeB { }
  cls MyTypeC { }

  sup MyTypeA {
    !public
    type X = MyTypeB
  }

  sup MyTypeB {
    !public
    type Y = MyTypeC
  }

  fun f() -> Void {
    let x: MyTypeA::X::Y
    x = MyTypeC()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_nested_type_generic, R"(
  cls MyType[T] { }
  sup [T] MyType[T] {
    !public
    type X = T
  }

  fun f() -> Void {
    let x: MyType[S32]::X
    x = 10
  }
)");

// Todo: Commented out - this crashes the compiler rather than failing.
//  segfaults on a null TypeSymbol in LetStatementUninitializedAst::Stage7_AnalyseSemantics - a nested associated type
//  reached through several levels of generic "type" aliases.
// SPP_TEST_SHOULD_PASS_SEMANTIC(
//     TestTypeAst,
//     test_valid_nested_type_nested_generics, R"(
//     cls TypeA[T, A, B] { }
//     cls TypeB[U, B] { }
//     cls TypeC[V] { }
//
//     sup [V] TypeC[V] {
//         !public
//         type InnerC[P] = TypeB[V, P]
//     }
//
//     sup [U, B] TypeB[U, B] {
//         !public
//         type InnerB[Q] = TypeA[U, Q, B]
//     }
//
//     sup [T, A, B] TypeA[T, A, B] {
//         !public
//         type InnerA[R] = (T, B, A, R)
//     }
//
//     fun f() -> Void {
//         let x: TypeC[S32]::InnerC[Str]::InnerB[Bool]::InnerA[U64]
//         x = (10, Str::from("hello"), false, 10_u64)
//     }
// )");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_nested_type_at_top_level, R"(
  cls TypeA { }
  sup TypeA {
    !public
    type X = Str
  }

  fun f(a: TypeA::X) -> TypeA::X {
    ret Str::from("hello world")
  }
)");

// A type named through another is that type's, or a super class's: not one
// declared around it, which the name alone would find.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeLookup,
  test_valid_named_as_an_outer_type, R"(
  cls B { }
  sup B { !public type Str = U32 }
  fun f() -> Void {
    let a: B::Str
    a = 1_u32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeLookup,
  test_invalid_outer_type_of_the_same_name,
  SppTypeMismatchError, R"(
  cls B { }
  sup B { !public type Str = U32 }
  fun f() -> Void {
    let a: B::Str
    a = Str::from("x")
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeLookup,
  test_invalid_type_declared_around_the_owner,
  SppIdentifierUnknownError, R"(
  cls X { }
  cls B { }
  fun f() -> Void { let a: B::X }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeLookup,
  test_invalid_generic_type_declared_around_the_owner,
  SppIdentifierUnknownError, R"(
  cls B { }
  fun f() -> Void { let a: B::Vec[U32] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeLookup,
  test_invalid_outer_type_through_an_alias_target,
  SppIdentifierUnknownError, R"(
  cls B { }
  type H = B::U32
  fun f() -> Void { let a: H }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeLookup,
  test_valid_nested_type_of_a_nested_type, R"(
  cls A { }
  cls B { }
  sup A { !public type In = U32 }
  sup B { !public type Mid = A }
  fun f() -> Void {
    let a: B::Mid::In
    a = 1_u32
  }
)");

// A nested type is found through its owner's "sup" blocks, so a declaration that
// names one is worked out once those can be read.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_sup_header, R"(
  cls B { }
  sup B { !public type X = U32 }
  cls G[T] { }
  cls A { }
  sup A ext G[B::X] { }
  sup A { !public fun go(&self) -> B::X { ret 1_u32 } }
  fun f() -> U32 { let a = A()
    ret a.go() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_attribute_and_default, R"(
  cls B { }
  sup B { !public type X = U32 }
  cls G[T = B::X] {
    !public t: T
    !public x: B::X
  }
  fun f(g: G) -> U32 { ret g.t + g.x }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_generic_constraint, R"(
  cls K { }
  sup K { !public fun k(&self) -> U32 { ret 1_u32 } }
  cls B { }
  sup B { !public type X = K }
  fun f[T: B::X](t: T) -> U32 { ret t.k() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_constraint_of_a_sup_block, R"(
  cls K { }
  cls A { }
  sup A ext K { }
  cls B { }
  sup B { !public type X = K }
  cls W[T] { }
  sup [T: B::X] W[T] { !public fun go(&self) -> U32 { ret 1_u32 } }
  fun f(w: W[A]) -> U32 { ret w.go() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_alias_target, R"(
  cls B { }
  sup B { !public type X = U32 }
  type H = B::X
  cls G[T] { }
  cls A { }
  sup A ext G[H] { }
  fun f(h: H) -> B::X { ret h }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_function_overloads, R"(
  cls B { }
  sup B { !public type X = U32
    !public type Y = U8 }
  fun g(a: B::X) -> U32 { ret a }
  fun g(a: B::Y) -> U8 { ret a }
  fun f() -> U32 { ret g(1_u32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_method_overloads, R"(
  cls A { }
  sup A {
    !public type X = U32
    !public type Y = U8
    !public fun g(&self, a: Self::X) -> U32 { ret a }
    !public fun g(&self, a: Self::Y) -> U8 { ret a }
  }
  fun f() -> U32 { let a = A()
    ret a.g(1_u32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_inherited, R"(
  cls B { }
  sup B { !public type X = U32 }
  cls C { }
  sup C ext B { }
  fun f(a: C::X) -> C::X { ret a }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_block_naming_its_owners_nested_type, R"(
  cls G[T] { }
  cls B { }
  sup B ext G[B::X] { }
  sup B { !public type X = U32 }
  fun f(a: B::X) -> U32 { ret a }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_block_whose_header_names_a_value, R"(
  cmp fun two() -> U32 { ret 2_u32 }
  cls G[cmp n: U32] { }
  cls I[T] { }
  cls B { }
  cls A { }
  sup [cmp n: U32] G[n] { !public type X = U32 }
  sup B ext G[two()] { }
  sup A ext I[B::X] { }
  sup A { !public fun go(&self) -> B::X { ret 1_u32 } }
  fun f() -> U32 { let a = A()
    ret a.go() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_block_over_a_type_naming_a_value, R"(
  cmp fun two() -> U32 { ret 2_u32 }
  cls I[T] { }
  cls B[cmp n: U32] { }
  cls A { }
  sup B[two()] { !public type X = U32 }
  sup A ext I[B[2_u32]::X] { }
  fun f(a: B[2_u32]::X) -> U32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_invalid_block_naming_the_type_it_gives,
  SppCompTimeConstantError, R"(
  cls G[T] { }
  sup [T] G[T] { !public type X = U32 }
  cls B { }
  sup B ext G[B::X] { }
  fun f(a: B::X) -> U32 { ret a }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_valid_borrowed_parameters, R"(
  cls W { !public n: U32 }
  cls B { }
  sup B { !public type X = W }
  sup W { !public type Z = Self
    !public fun g(&self, o: &Self::Z) -> U32 { ret o.n } }
  fun p(a: &mut B::X) -> Void { a.n = 2_u32 }
  fun f() -> U32 {
    let mut w = W(n=1_u32)
    p(&mut w)
    let v = W(n=3_u32)
    ret w.g(&v)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_invalid_value_for_a_borrowed_parameter,
  SppFunctionCallNoValidSignaturesError, R"(
  cls W { }
  cls B { }
  sup B { !public type X = W }
  fun p(a: &B::X) -> Void { }
  fun f() -> Void {
    let w = W()
    p(w)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_invalid_borrowed_return_type,
  SppSecondClassBorrowViolationError, R"(
  cls W { }
  cls B { }
  sup B { !public type X = W }
  fun p(a: &B::X) -> &B::X { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_invalid_unknown_in_a_signature,
  SppIdentifierUnknownError, R"(
  cls B { }
  sup B { !public type X = U32 }
  fun f(a: B::Y) -> Void { }
)");

// Which type a block is over is needed before any block can be read.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_invalid_block_over_a_nested_type_not_yet_supported,
  SppFeatureNotYetSupportedError, R"(
  cls K { }
  cls B { }
  sup B { !public type X = K }
  sup B::X { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNestedTypeInDeclarations,
  test_invalid_block_over_an_alias_of_a_nested_type_not_yet_supported,
  SppFeatureNotYetSupportedError, R"(
  cls K { }
  cls B { }
  sup B { !public type X = K }
  type H = B::X
  sup H { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_inherited_nested_type, R"(
  cls Base { }
  sup Base {
    !public
    type X = Str
  }

  cls C { }
  sup C ext Base { }

  fun f() -> Void {
    let x: C::X
    x = Str::from("hello")
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeAst,
  test_invalid_ambiguous_nested_type,
  SppAmbiguousMemberAccessError, R"(
  cls Base1 { }
  sup Base1 {
    !public
    type X = Str
  }

  cls Base2 { }
  sup Base2 {
    !public
    type X = Bool
  }

  cls C { }
  sup C ext Base1 { }
  sup C ext Base2 { }

  fun f() -> Void {
    let x: C::X
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeAst,
  test_valid_namespaced_zero_type_as_a_value, R"(
  fun f() -> Opt[S32] {
    ret std::option::None
  }
)");

// A shorthand, or a type in brackets, can stand wherever a name can: after a "&",
// and on either side of an "or".

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeOperands,
  test_valid_borrowed_tuple, R"(
  fun f(a: &(U8, U16)) -> U8 { ret a.0 }
  fun g(a: &mut (U8, U16)) -> Void { a.0 = 3_u8 }
  fun h() -> Void {
    let mut t = (1_u8, 2_u16)
    g(&mut t)
    let x = f(&t)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeOperands,
  test_valid_borrowed_array, R"(
  fun f(a: &[U8; 2_uz]) -> Void { }
  fun g(a: &mut [U8; 2_uz]) -> Void { }
  fun h() -> Void {
    let mut t = [1_u8, 2_u8]
    g(&mut t)
    f(&t)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeOperands,
  test_valid_borrowed_type_in_brackets, R"(
  fun f(a: &(U8 or Bool)) -> Void { }
  fun h() -> Void {
    let t: U8 or Bool = 1_u8
    f(&t)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeOperands,
  test_valid_borrowed_tuple_in_a_function_type_and_a_closure, R"(
  fun g(a: &(U8, U16)) -> Void { }
  fun f(h: FunRef[(&(U8, U16),), Void]) -> Void { }
  fun h() -> Void {
    f(g)
    let t = (1_u8, 2_u16)
    let c = |a: &(U8, U16)| 1_u32
    let n = c(&t)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeOperands,
  test_valid_shorthands_as_members_of_a_variant, R"(
  fun f(a: (U8, U16) or Bool) -> Void { }
  fun g(a: Bool or [U8; 2_uz]) -> Void { }
  fun k(a: Bool or (U8 or U16)) -> Void { }
  fun h() -> Void {
    f((1_u8, 2_u16))
    f(true)
    g([1_u8, 2_u8])
    k(1_u16)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeOperands,
  test_invalid_value_for_a_borrowed_tuple,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f(a: &(U8, U16)) -> Void { }
  fun h() -> Void { f((1_u8, 2_u16)) }
)");
