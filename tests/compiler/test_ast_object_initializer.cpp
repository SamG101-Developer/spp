#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_generic_type_invalid_usage,
  SppArgumentNameInvalidError, R"(
  fun f[T]() -> Void {
    let foo = T(a=1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_generic_type_valid_usage, R"(
  fun f[T]() -> Void {
    let foo = T()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_object_initializer_generic_inference, R"(
  cls Foo[T] {
    !public a: T
  }

  fun f() -> Void {
    let foo = Foo(a=1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_object_initializer_overridden_abstract_base_class, R"(
  cls Foo {
    !public a: S32
  }

  cls Bar { }

  sup Foo {
    !abstract_method
    !public
    fun f() -> Void { }
  }

  sup Bar ext Foo {
    fun f() -> Void { }
  }

  fun f() -> Void {
    let foo = Bar()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_object_initializer_generic_constrained_attribute, R"(
  cls Foo {
    !public a: S32
  }

  fun f[T: Foo]() -> Void {
    let foo = T(a=1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_object_initializer_generic_constrained_attribute_nested_generic, R"(
  cls Foo {
    !public a: S32
  }

  cls Wrapper[U] {
    !public inner: U
  }

  fun f[T: Foo]() -> Void {
    let foo = Wrapper[T](inner=T(a=1))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_object_initializer_generic_constrained_attribute_default_filled, R"(
  cls Foo {
    !public a: S32
  }

  cls Wrapper[U] {
    !public inner: U
  }

  fun g[T: Foo]() -> Wrapper[T] {
    ret Wrapper[T]()
  }

  fun f() -> Void {
    let x = g[Foo]()
  }
)");

// A plain alias of "Vec" links the template's scope, where the attribute "RawBuf[T, A]" has no symbol.
// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_object_initializer_through_an_alias_of_a_vector, R"(
  type VecAlias = Vec[S32]

  fun f() -> Void {
    let v = VecAlias()
  }
)");

// A zero type has exactly one value, written as the type's name. Writing it as an initializer ("Marker()") is an
// error wherever the type is named concretely; through a generic parameter ("T()") it is how a value of whatever the
// parameter becomes is asked for, so it is allowed whatever that turns out to be.

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  AstObjectInitializerAst,
  test_invalid_zero_type_initialized,
  SppObjectInitializerZeroTypeError, "Marker()", R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  fun f() -> Void {
    let m = Marker()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_none_initialized,
  SppObjectInitializerZeroTypeError, R"(
  fun f() -> Opt[S32] {
    ret None()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_zero_type_initialized_through_an_alias,
  SppObjectInitializerZeroTypeError, R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  type Alias = Marker

  fun f() -> Void {
    let m = Alias()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_zero_type_initialized_as_self,
  SppObjectInitializerZeroTypeError, R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  sup Marker {
    fun make() -> Self {
      ret Self()
    }
  }
)");

// Inside a generic function, a zero type named concretely is still written concretely.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_zero_type_initialized_concretely_in_a_generic_function,
  SppObjectInitializerZeroTypeError, R"(
  fun none_of[T]() -> Opt[T] {
    ret None()
  }

  fun f() -> Void {
    let x = none_of[S32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_zero_type_used_by_name, R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  fun g() -> Opt[S32] {
    ret None
  }

  fun f() -> Void {
    let m = Marker
    let x = g()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generic_parameter_initialized_as_a_zero_type, R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  fun make[T]() -> T {
    ret T()
  }

  fun f() -> Void {
    let m = make[Marker]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generic_parameter_initialized_as_an_ordinary_type, R"(
  cls Empty { }

  fun make[T]() -> T {
    ret T()
  }

  fun f() -> Void {
    let e = make[Empty]()
  }
)");

// A default argument is copied into each call, where the parameter has no name: it is still "A()" as written.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generic_default_argument_as_a_zero_type, R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  fun take[A](a: A = A()) -> A {
    ret a
  }

  fun f() -> Void {
    let m = take[Marker]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_method_called_on_a_zero_type_by_name, R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  sup Marker {
    !public
    fun same(self) -> Self {
      ret self
    }
  }

  fun f() -> Void {
    let m = Marker.same()
  }
)");

// The compiler builds an initializer for its own analysis here; only what the author writes is held to the rule.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_uninitialised_let_of_a_zero_type, R"(
  !zero_type
  cls Marker { }

  sup Marker ext Copy { }

  fun f() -> Void {
    let m: Marker
    m = Marker
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_generator_initialized,
  SppObjectInitializerGeneratorError, R"(
  fun f() -> Void {
    let g = std::generator::Gen[S32]()
    std::mem::ops::drop(g)
  }
)");

// An attribute a class inherits ("sup [T] D[T] ext Base[T]") infers the class's arguments as its own attributes do.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generic_arguments_inferred_from_an_inherited_attribute, R"(
  cls Base[T] { !public x: T }
  cls D[U] { }
  sup [U] D[U] ext Base[U] { }

  fun f() -> Void {
    let d = D(x=1_s32)
    let e: D[S32] = d
  }
)");

// A default construction (or an attribute left out) fills with zero, which a "NonNull" anywhere inside cannot be: E139,
// at the initializer the author wrote, naming the path to it. A "RawBuf" (null, capacity 0) is the one valid zero
// holding one, so "Vec()" and "Str()" stay allowed, as does any type of numbers.

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  AstObjectInitializerAst,
  test_invalid_non_null_default_constructed,
  SppObjectInitializerNullPointerError, "std::mem::pointer::NonNull[S32]()", R"(
  fun f() -> Void {
    let p = std::mem::pointer::NonNull[S32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_smart_pointer_default_constructed,
  SppObjectInitializerNullPointerError, R"(
  fun f() -> Void {
    let s = Single[S32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_attribute_holding_a_non_null_left_out,
  SppObjectInitializerNullPointerError, R"(
  cls Holder {
    !public a: S32
    !public inner: Single[S32]
  }

  fun f() -> Void {
    let h = Holder(a=1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_array_of_smart_pointers_default_constructed,
  SppObjectInitializerNullPointerError, R"(
  fun f() -> Void {
    let a = Arr[Single[S32], 2_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_tuple_attribute_holding_a_smart_pointer_left_out,
  SppObjectInitializerNullPointerError, R"(
  cls Holder {
    !public pair: (S32, Single[S32])
  }

  fun f() -> Void {
    let h = Holder()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_generic_default_construction_instantiated_with_a_smart_pointer,
  SppObjectInitializerNullPointerError, R"(
  fun make[T]() -> T {
    ret T()
  }

  fun f() -> Void {
    let s = make[Single[S32]]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_default_constructions_whose_zero_is_valid, R"(
  cls Point {
    !public x: S32
    !public y: F64
  }

  fun make[T]() -> T {
    ret T()
  }

  fun f() -> Void {
    let v = Vec[S32]()
    let s = Str()
    let a = Arr[F64, 4_uz]()
    let p = Point()
    let q = make[Vec[Str]]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_attribute_holding_a_non_null_given_or_filled, R"(
  cls Holder {
    !public a: S32
    !public inner: Single[S32]
  }

  fun f() -> Void {
    let h = Holder(a=1, inner=Single[S32]::new(5_s32))
    let g = Holder(a=2, ..h)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_array_literal_through_a_generic_alias, R"(
  cls Box[T] { !public v: T }
  type Pair[A] = Box[Arr[A, 2_uz]]

  fun f() -> Void {
    let b = Pair[U32](v=[1_u32, 2_u32])
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_array_literal_through_an_alias_swapping_comp_parameters, R"(
  cls Grid[T, cmp n: USize, cmp m: USize] { !public rows: Arr[Arr[T, m], n] }
  type Flip[T, cmp p: USize, cmp q: USize] = Grid[T, q, p]

  fun f() -> Void {
    let g = Flip[U32, 2_uz, 1_uz](rows=[[1_u32, 2_u32]])
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_array_literal_through_a_generic_alias,
  SppTypeMismatchError, R"(
  cls Box[T] { !public v: T }
  type Pair[A] = Box[Arr[A, 2_uz]]

  fun f() -> Void {
    let b = Pair[U32](v=[true, false])
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_initializer_of_an_alias_in_a_generic_block, R"(
  cls Box[T] { !public v: T }
  cls Holder[Q] { !public w: Q }

  sup [Q: Copy] Holder[Q] {
    !public type Inner = Box[Q]
    !public fun go(&self, x: Q) -> Inner {
      ret Inner(v=x)
    }
  }

  fun f() -> Void {
    let h = Holder[U32](w=1_u32)
    let k = Holder[Bool](w=true)
    let a = h.go(4_u32)
    let b = k.go(false)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_default_initializer_of_an_alias_in_a_generic_block, R"(
  cls Box[T] { !public v: T }
  cls Holder[Q] { !public w: Q }

  sup [Q: Copy] Holder[Q] {
    !public type Inner = Box[Q]
    !public fun go(&self, x: Q) -> Inner {
      ret Inner()
    }
  }

  fun f() -> Void {
    let h = Holder[U32](w=1_u32)
    let k = Holder[Bool](w=true)
    let a = h.go(4_u32)
    let b = k.go(false)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_local_of_an_alias_in_a_generic_block, R"(
  cls Box[T] { !public v: T }
  cls Holder[Q] { !public w: Q }

  sup [Q: Copy] Holder[Q] {
    !public type Inner = Box[Q]
    !public type Pair = Box[Arr[Q, 2_uz]]

    !public fun go(&self, x: Q) -> Q {
      let a = Inner(v=x)
      let b = Pair(v=[x, x])
      ret a.v
    }

    !public fun zero(&self) -> Q {
      let a = Inner()
      ret a.v
    }
  }

  fun f() -> Void {
    let h = Holder[U32](w=1_u32)
    let k = Holder[Bool](w=true)
    let a = h.go(4_u32)
    let b = k.go(false)
    let c = h.zero()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_alias_of_a_generic_block_named_from_outside, R"(
  cls Box[T] { !public v: T }
  cls Holder[Q] { !public w: Q }

  sup [Q: Copy] Holder[Q] {
    !public type Inner = Box[Q]
  }

  fun f() -> Void {
    let a = Holder[U32]::Inner(v=4_u32)
    let b = Holder[Bool]::Inner(v=true)
  }
)");

// What the other arguments leave open is inferred from "..base".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generic_inferred_from_the_default, R"(
  cls P[T] {
    !public a: T
    !public b: U32
  }

  fun f() -> Void {
    let base = P(a=1_u32, b=2_u32)
    let over = P(b=20_u32, ..base)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generics_inferred_from_an_argument_and_the_default, R"(
  cls P[T, U] {
    !public a: T
    !public b: U
  }

  fun want(p: P[Bool, U32]) -> Void { }

  fun f() -> Void {
    let base = P(a=true, b=2_u32)
    want(P(a=false, ..base))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_comp_generic_inferred_from_the_default, R"(
  cls P[T, cmp n: USize] {
    !public a: [T; n]
    !public b: U32
  }

  fun f() -> Void {
    let base = P(a=[1_u32, 2_u32], b=2_u32)
    let over = P(b=20_u32, ..base)
    let x: [U32; 2_uz] = over.a
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generic_of_an_alias_inferred_from_the_default, R"(
  cls P[T, U] {
    !public a: T
    !public b: U
    !public c: U32
  }
  type Twice[A] = P[A, A]

  fun f() -> Void {
    let base = Twice[Bool](a=true, b=false, c=1_u32)
    let over = Twice(c=20_u32, ..base)
    let x: Bool = over.b
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstObjectInitializerAst,
  test_valid_generic_inferred_from_the_default_in_a_generic_function, R"(
  cls P[T] {
    !public a: T
    !public b: U32
  }

  fun with_b[T](p: P[T], b: U32) -> P[T] { ret P(b=b, ..p) }

  fun f() -> Void {
    let x = with_b(P(a=true, b=1_u32), 2_u32)
    let y = with_b(P(a=Str::from("a"), b=1_u32), 2_u32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_default_of_another_instance_than_an_argument_gives,
  SppTypeMismatchError, R"(
  cls P[T] {
    !public a: T
    !public b: U32
  }

  fun f() -> Void {
    let base = P(a=1_u32, b=2_u32)
    let over = P(a=true, ..base)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstObjectInitializerAst,
  test_invalid_default_of_another_instance_than_written,
  SppTypeMismatchError, R"(
  cls P[T] {
    !public a: T
    !public b: U32
  }

  fun f() -> Void {
    let base = P(a=1_u32, b=2_u32)
    let over = P[Bool](b=20_u32, ..base)
  }
)");
