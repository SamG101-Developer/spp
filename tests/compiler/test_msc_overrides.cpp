#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_overrides, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f(&self) -> Void { }

    !virtual_method
    !public
    fun f(&self, a: A) -> Void {
    }

    !virtual_method
    !public
    fun f(&self, a: Bool, b: S32) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B()
    b.f()
    b.f(A())
    b.f(true, 1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_overrides_with_generics, R"(
  cls A[T] { }
  cls B[T] { }

  sup [T] A[T] {
    !virtual_method
    !public
    fun f(&self) -> Void { }

    !virtual_method
    !public
    fun f(&self, a: T) -> T { ret a }

    !virtual_method
    !public
    fun f(&self, a: Bool, b: S32) -> Void { }
  }

  sup [T] B[T] ext A[T] {
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B[S32]()
    b.f()
    let mut x = b.f(1)
    x = 123
    b.f(true, 1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_overrides_with_generics_complex, R"(
  cls A[T] { }
  cls B[T] { }

  sup [T] A[T] {
    !virtual_method
    !public
    fun f(&self) -> Void { }

    !virtual_method
    !public
    fun f(&self, a: T) -> Vec[T] {
      ret Vec[T]()
    }

    !virtual_method
    !public
    fun f(&self, a: Bool, b: S32) -> Void { }
  }

  sup [T] B[T] ext A[T] {
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B[S32]()
    b.f()
    let mut x = b.f(1)
    std::mem::ops::drop(x)
    x = Vec[S32]()
    b.f(true, 1)

  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_coroutine_overrides_with_generics, R"(
  cls A[T] { }
  cls B[T] { }

  sup [T] A[T] {
    !virtual_method
    !public
    cor c(&self) -> Gen[&T, Bool] { }

    !virtual_method
    !public
    cor c(&self, a: T) -> Gen[&T, Bool] {
    }

    !virtual_method
    !public
    cor c(&self, a: Bool, b: S32) -> Gen[&T, Bool] { }
  }

  sup [T] B[T] ext A[T] {
    cor c(&self) -> Gen[&T, Bool] { }
  }

  fun test_fn() -> Void {
    let b = B[S32]()
    {
      let mut coroutine = b.c(123)
      let v = coroutine.res(false)
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_call,
  SppFunctionCallNoValidSignaturesError, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f(&self) -> Void { }

    !virtual_method
    !public
    fun f(&self, a: A) -> Void { }

    !virtual_method
    !public
    fun f(&self, a: Bool, b: S32) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }

  fun test_fn() -> Void {
    let b = B()
    b.f("a")
  }
)");

// A base method that is neither `virtual_method` nor `abstract_method` cannot be overridden.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_non_virtual_method,
  SppSuperimpositionExtensionNonVirtualMethodOverriddenError, R"(
  cls A { }
  cls B { }

  sup A {
    !public
    fun f(&self) -> Void { }
  }

  sup B ext A {
    fun f(&self) -> Void { }
  }
)");

// A method defined in an `ext` block must correspond to a method on the base type; a brand-new
// method that overrides nothing is invalid.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_ext_method_not_on_base,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f(&self) -> Void { }
  }

  sup B ext A {
    fun g(&self) -> Void { }
  }
)");

// An override may narrow what the method it overrides returns: whatever it returns is still what the base promises.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_override_narrows_the_return_type, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f(&self) -> S32 or Bool { ret true }
  }

  sup B ext A {
    fun f(&self) -> S32 { ret 1_s32 }
  }
)");

// An override may not widen it: a caller of the base's method would be handed what the base never returns.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_widens_the_return_type,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f(&self) -> S32 { ret 1_s32 }
  }

  sup B ext A {
    fun f(&self) -> S32 or Bool { ret 1_s32 }
  }
)");

// Nor widen it inside an argument ("Indexed[&T or None]" for "Indexed[&T]"), which the old check accepted by reading
// the two return types the wrong way round.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_widens_a_return_type_argument,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f(&self) -> Opt[S32] { ret None }
  }

  sup B ext A {
    fun f(&self) -> Opt[S32 or Bool] { ret None }
  }
)");

// An override that matches nothing leaves the abstract method unimplemented, so the type is abstract. The bad
// override is the cause and must be what is reported, at the override, even when a use of the type is analysed first
// (the "std::mem::RawBuf::index_mut" case, which surfaced as an abstract use of "BigUInt" elsewhere in std).
SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestOverrides,
  test_invalid_override_reported_before_the_abstract_use_it_causes,
  SppSuperimpositionExtensionMethodInvalidError, "get", R"(
  cls Getter[T] { }

  sup [T] Getter[T] {
    !abstract_method
    !public
    cor get(&self) -> std::generator::Gen[T] { }
  }

  fun use_it(h: Holder[S32]) -> Void { }

  cls Holder[T] {
    v: T
  }

  sup [T] Holder[T] ext Getter[T] {
    cor get(&self) -> std::generator::Gen[T or Bool] { }
  }
)");

// A signature is the same up to renaming its own generics: the override's are the base's, by position.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_override_renames_its_generics, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f[G: Copy](&self, g: G) -> G { ret g }
  }

  sup B ext A {
    fun f[H: Copy](&self, g: H) -> H { ret g }
  }
)");

// By position, so swapping what two generics stand for is another signature.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_swaps_its_generics,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    !public
    fun f[G: Copy, K: Copy](&self, g: G, k: K) -> G { ret g }
  }

  sup B ext A {
    fun f[G: Copy, K: Copy](&self, g: K, k: G) -> G { ret k }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_override_with_comp_generic, R"(
  cls Base { }
  sup Base {
    !virtual_method
    !public
    fun f[cmp n: S32](&self) -> S32 { ret n }
  }
  cls Derived { }
  sup Derived ext Base {
    fun f[cmp m: S32](&self) -> S32 { ret m + 1 }
  }
  fun test_fn() -> Void {
    let d = Derived()
    let x = d.f[5]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_generic_kind_differs,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls Base { }
  sup Base {
    !virtual_method
    !public
    fun f[T](&self) -> S32 { ret 1 }
  }
  cls Derived { }
  sup Derived ext Base {
    fun f[cmp n: S32](&self) -> S32 { ret n }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_destructured_parameter_names_differ,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls Base { }
  sup Base {
    !virtual_method
    !public
    fun f(&self, (a, b): (S32, S32)) -> S32 { ret a }
  }
  cls Derived { }
  sup Derived ext Base {
    fun f(&self, (a, c): (S32, S32)) -> S32 { ret a }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_destructured_parameter_arity_differs,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls Base { }
  sup Base {
    !virtual_method
    !public
    fun f(&self, (a, b): (S32, S32)) -> S32 { ret a }
  }
  cls Derived { }
  sup Derived ext Base {
    fun f(&self, (a, b, c): (S32, S32, S32)) -> S32 { ret a }
  }
)");

// The type is used by a value in a "sup" header, before any block's members are
// checked: the bad override is reported, not the abstract type it leaves.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_misnamed_override_of_a_type_a_sup_header_uses,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  sup A {
    !abstract_method
    !public
    cmp fun k(&self) -> U32 { }
  }

  cls B { }
  sup B ext A {
    cmp fun j(&self) -> U32 { ret 4_u32 }
  }

  cmp fun n() -> U32 {
    let b = B()
    ret b.k()
  }

  cls C[T, cmp n: U32] { a: T }
  sup C[U32, n()] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_with_another_signature_of_a_type_a_sup_header_uses,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  sup A {
    !abstract_method
    !public
    cmp fun k(&self) -> U32 { }
  }

  cls B { }
  sup B ext A {
    cmp fun k(&self, a: U32) -> U32 { ret a }
  }

  cmp fun n() -> U32 {
    let b = B()
    ret b.k()
  }

  cls C[T, cmp n: U32] { a: T }
  sup C[U32, n()] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_override_of_a_type_a_sup_header_uses, R"(
  cls A { }
  sup A {
    !abstract_method
    !public
    cmp fun k(&self) -> U32 { }
  }

  cls B { }
  sup B ext A {
    cmp fun k(&self) -> U32 { ret 4_u32 }
  }

  cmp fun n() -> U32 {
    let b = B()
    ret b.k()
  }

  cls C[T, cmp n: U32] { a: T }
  sup C[U32, n()] { }
)");

// A method over its block's pack is overridden by one with a parameter for each type the super class binds the pack to,
// named as it likes (E62 until 2027-01-01).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_override_of_a_pack_by_its_parameters, R"(
  cls Call[Args, Out] { }
  sup [Out, ..Ts] Call[Tup[Ts], Out] {
    !abstract_method
    !public
    fun call(&self, ..args: Ts) -> Out { }
  }

  cls A { }
  sup A ext Call[(S32, Bool), U8] {
    fun call(&self, x: S32, y: Bool) -> U8 { ret 1_u8 }
  }

  cls B { }
  sup B ext Call[(), U8] {
    fun call(&self) -> U8 { ret 1_u8 }
  }

  fun f() -> U8 {
    let a = A()
    let b = B()
    ret a.call(1_s32, true) + b.call()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_of_a_pack_by_another_type,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls Call[Args, Out] { }
  sup [Out, ..Ts] Call[Tup[Ts], Out] {
    !abstract_method
    !public
    fun call(&self, ..args: Ts) -> Out { }
  }

  cls A { }
  sup A ext Call[(S32,), U8] {
    fun call(&self, x: Bool) -> U8 { ret 1_u8 }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_of_a_pack_by_fewer_parameters,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls Call[Args, Out] { }
  sup [Out, ..Ts] Call[Tup[Ts], Out] {
    !abstract_method
    !public
    fun call(&self, ..args: Ts) -> Out { }
  }

  cls A { }
  sup A ext Call[(S32, S32), U8] {
    fun call(&self, x: S32) -> U8 { ret 1_u8 }
  }
)");

// A pack of one type is of any length, so no one parameter overrides it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestOverrides,
  test_invalid_override_of_a_pack_of_one_type_by_a_parameter,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  sup A {
    !virtual_method
    !public
    fun f(&self, ..xs: S32) -> Void { }
  }

  cls B { }
  sup B ext A {
    fun f(&self, xs: S32) -> Void { }
  }
)");

// A block whose super class is over its own pack binds it, so the type is that super class with its own list (E78 until
// 2027-01-01, as the super class was left "Take[Tup[Ts], Out]").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestOverrides,
  test_valid_super_class_over_the_blocks_pack_meets_a_constraint, R"(
  cls Call[Args, Out] { }
  sup [Out, ..Ts] Call[Tup[Ts], Out] {
    !abstract_method
    !public
    fun call(&self, ..args: Ts) -> Out { }
  }

  cls Take[Args, Out] { }
  sup [Out, ..Ts] Take[Tup[Ts], Out] {
    !abstract_method
    !public
    fun take(&self, ..args: Ts) -> Out { }
  }
  sup [Out, ..Ts] Call[Tup[Ts], Out] ext Take[Tup[Ts], Out] {
    fun take(&self, ..args: Ts) -> Out { ret self.call(..args) }
  }

  cls A { }
  sup A ext Call[(S32, Bool), U8] {
    fun call(&self, x: S32, y: Bool) -> U8 { ret 1_u8 }
  }

  fun g[U, F: Take[(S32, Bool), U]](f: F) -> U { ret f.take(1_s32, true) }
  fun h() -> U8 { ret g(A()) }
)");
