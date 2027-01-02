#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_sup_prototype_functions_unknown_type,
  SppIdentifierUnknownError, R"(
  sup A {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_sup_prototype_functions_unknown_supertype,
  SppIdentifierUnknownError, R"(
  sup Bool ext A {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_generic_name, R"(
  cls A { }
  sup [T] T ext A { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  DISABLED_test_valid_superimposition_extension_generic_name_more_complex, R"(
  cls CanBorrowRef[T] { }
  sup [T] CanBorrowRef[T] {
    cor borrow_ref(&self) -> Gen[&T] {
      gen self
    }
  }

  cls CanBorrowMut[T] { }
  sup [T] CanBorrowMut[T] {
    cor borrow_mut(&mut self) -> Gen[&mut T] {
      gen self
    }
  }

  sup [T] T ext CanBorrowRef[T] { }
  sup [T] T ext CanBorrowMut[T] { }

  fun f() -> Void {
    let x = 123
    let y = x.borrow_ref()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_generic_superclass,
  SppGenericTypeInvalidUsageError, R"(
  sup [T] Vec[T] ext T { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_unconstrained_generic,
  SppSuperimpositionUnconstrainedGenericParameterError, R"(
  sup [T] Bool ext S32 { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_optional_generic,
  SppSuperimpositionOptionalGenericParameterError, R"(
  sup [T = Bool] Vec[T] ext S32 { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_duplication_superclass,
  SppSuperimpositionDoubleExtensionError, R"(
  sup Bool ext Str { }
  sup Bool ext Str { }
)");

// Of two blocks extending a type with one super class, the narrower is attached ("sup_blocks::IsWithin"); neither
// within the other is a double extension where both apply, and each within the other always is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_unordered_constraints_never_both_apply, R"(
  cls A { }
  cls B { }
  cls Z { }
  cls Foo[T] { }
  sup [T: A] Foo[T] ext Z { }
  sup [T: B] Foo[T] ext Z { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_narrower_constraint_attached, R"(
  cls A { }
  cls B { }
  cls Z { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Y { }
  sup Y ext A { }
  cls Foo[T] { }
  sup [T: A] Foo[T] ext Z { }
  sup [T: A and B] Foo[T] ext Z { }

  fun f() -> Void {
    let x = Foo[X]()
    let y = Foo[Y]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_unordered_constraints_both_apply,
  SppSuperimpositionDoubleExtensionError, R"(
  cls A { }
  cls B { }
  cls Z { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Foo[T] { }
  sup [T: A] Foo[T] ext Z { }
  sup [T: B] Foo[T] ext Z { }

  fun f() -> Void {
    let x = Foo[X]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_equivalent_patterns,
  SppSuperimpositionDoubleExtensionError, R"(
  cls Z { }
  cls Foo[T] { }
  sup [T] Foo[T] ext Z { }
  sup [U] Foo[U] ext Z { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_cyclic_extension,
  SppSuperimpositionCyclicExtensionError, R"(
  sup Bool ext Str { }
  sup Str ext Bool { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_self_extension,
  SppSuperimpositionSelfExtensionError, R"(
  cls A { }
  sup A ext A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_invalid_override_method_1,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  sup A {
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    fun g(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_invalid_override_method_2,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  sup A {
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    fun f(&mut self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_invalid_override_method_3,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  sup A {
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    fun f(&self, x: Bool = true) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_invalid_override_method_4,
  SppSuperimpositionExtensionMethodInvalidError, R"(
  cls A { }
  sup A {
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    fun f(&self) -> Bool { ret true }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_non_virtual_method_override,
  SppSuperimpositionExtensionNonVirtualMethodOverriddenError, R"(
  cls A { }
  sup A {
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_invalid_type_statement,
  SppSuperimpositionExtensionTypeStatementInvalidError, R"(
  cls A { }

  cls B { }
  sup B ext A {
    type X = Str
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_invalid_cmp_statement,
  SppSuperimpositionExtensionCmpStatementInvalidError, R"(
  cls A { }

  cls B { }
  sup B ext A {
    cmp x: Str = "hello world"
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_cmp_statement_type_mismatch,
  SppSuperimpositionExtensionCmpStatementInvalidError, R"(
  cls A { }
  sup A {
    !public cmp x: Bool = true
  }

  cls B { }
  sup B ext A {
    cmp x: S32 = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_cmp_statement_override, R"(
  cls A { }
  sup A {
    !public cmp x: &StrView = "hello world"
  }

  cls B { }
  sup B ext A {
    cmp x: &StrView = "goodbye world"
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_type_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  cls A { }
  sup &mut A ext S32 { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_type_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  cls A { }
  sup &A ext S32 { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_supertype_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  cls A { }
  sup A ext &mut S32 { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_supertype_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  cls A { }
  sup A ext &S32 { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_generic_variants, R"(
  cls BaseClass[T] { }

  cls A { }
  sup A ext BaseClass[S32] { }
  sup A ext BaseClass[Bool] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_stateful, R"(
  cls A { !public a: S32 }
  cls B { !public b: S32 }

  sup A {
    !virtual_method
    !public
    fun f(mut self) -> Void {
      self.a = 100
    }
  }

  sup B ext A {
    fun f(mut self) -> Void {
      let Self(mut a, b) = self
      a = b
    }
  }

  fun f() -> Void {
    let b = B(b=200)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_generics_1, R"(
  cls A[T] { !public a: T }
  cls B[T] { !public b: T }

  sup [T] A[T] {
    !virtual_method
    !public
    fun f(mut self) -> Void {
    }
  }

  sup [T] B[T] ext A[T] {
    fun f(mut self) -> Void {
      let Self(mut a, b) = self
      std::mem::ops::drop(a)
      a = b
    }
  }

  fun f() -> Void {
    let b = B(b=100)
  }
)");

// An extension that grows its own type never ends, which a use of the type reports; the declaration alone, like any
// generic code nothing instantiates, is not read far enough to.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_instantiation_depth,
  SppGenericInstantiationDepthError, R"(
  cls Box[T] { }

  sup [T] Box[T] ext Box[Box[T]] { }

  fun f() -> Void {
    let b = Box[S32]()
    std::mem::ops::drop(b)
  }
)");

// An extension naming a doubling instance of its own class grows faster than the depth limit catches it: bounded by
// its size, as a function's instantiation is. It ran until memory was exhausted.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_doubling_instantiation,
  SppGenericInstantiationDepthError, R"(
  cls Box[T] { }

  sup [T] Box[T] ext Box[(T, T)] { }

  fun f() -> Void {
    let b = Box[S32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_external_copy_marker,
  SppSuperimpositionExternalMarkerExtensionError, "Copy", R"(
  sup Bool ext Copy { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_external_drop_marker,
  SppSuperimpositionExternalMarkerExtensionError, R"(
  use std::ops::drop::Drop

  sup Str ext Drop {
    fun drop(self) -> Void { }
  }
)");

// A copy holds what the original does, so a "Copy" type has no destructor of its own, whichever block comes first.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_copy_type_with_drop,
  SppSuperimpositionCopyAndDropError, R"(
  use std::ops::drop::Drop

  cls Handle { fd: S32 }
  sup Handle ext Copy { }
  sup Handle ext Drop {
    fun drop(self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_drop_type_made_copy_after,
  SppSuperimpositionCopyAndDropError, R"(
  use std::ops::drop::Drop

  cls Handle { fd: S32 }
  sup Handle ext Drop {
    fun drop(self) -> Void { }
  }
  sup Handle ext Copy { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_external_marker_generic_type,
  SppSuperimpositionExternalMarkerExtensionError, R"(
  sup [T] Vec[T] ext Copy { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_blanket_marker,
  SppSuperimpositionExternalMarkerExtensionError, R"(
  sup [T] T ext Copy { }
)");

// A forwarding marker changes which methods a call on the type finds, so it is restricted to the type's package too.
SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_external_fwd_ref_marker,
  SppSuperimpositionExternalMarkerExtensionError, "FwdRef[Str]", R"(
  use std::ops::fwd::FwdRef

  sup Bool ext FwdRef[Str] {
    cor fwd_ref(&self) -> GenOnce[&Str] { gen &Str::from("x") }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  AstSupPrototypeExtensionAst,
  test_invalid_superimposition_extension_external_fwd_mut_marker,
  SppSuperimpositionExternalMarkerExtensionError, "FwdMut[Str]", R"(
  use std::ops::fwd::FwdMut

  sup Bool ext FwdMut[Str] {
    cor fwd_mut(&mut self) -> GenOnce[&mut Str] { gen &mut Str::from("x") }
  }
)");

// A blanket extension naming its own parameter in the supertype ("T ext Wrap[T]") does not generate without end, the
// worry its Todo raised: "Wrap[S32]" is reached, and a method on it called, once.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_blanket_self_wrapping, R"(
  cls Wrap[T] { }
  sup [T] Wrap[T] {
    !public fun m(&self) -> Void { }
  }
  sup [T] T ext Wrap[T] { }

  fun f() -> Void {
    let x = 1
    x.m()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_own_copy_marker, R"(
  cls OwnCopyMarker { }
  sup OwnCopyMarker ext Copy { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_superimposition_extension_own_drop_marker, R"(
  use std::ops::drop::Drop

  cls OwnDropMarker { !public a: S32 }

  sup OwnDropMarker ext Drop {
    fun drop(self) -> Void {
      let Self(a) = self
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_extending_two_instantiations_of_one_generic_class, R"(
  cls Base[B] { }
  sup [B] Base[B] {
    !public fun f1(&self, a: B) -> B { ret a }
  }
  cls D { }
  sup D ext Base[Str] { }
  sup D ext Base[Bool] { }

  fun t() -> Void {
    let d = D()
    let mut x = d.f1(false)
    x = false
    let D(..) = d
  }
)");

// Supers are grouped as one where only call-bound parameters tell them apart; a template's own head parameters are
// compared at each instance, so "ext Y[T]" and "ext Y[Bool]" meet only at "X2[Bool]".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_head_bound_supers_apart_at_an_instance, R"(
  cls X2[T] { }
  cls Y[T] { }
  sup [T] X2[T] ext Y[T] { }
  sup [U] X2[U] ext Y[Bool] { }

  fun f() -> Void { let x = X2[S32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_head_bound_supers_meet_at_an_instance,
  SppSuperimpositionDoubleExtensionError, R"(
  cls X2[T] { }
  cls Y[T] { }
  sup [T] X2[T] ext Y[T] { }
  sup [U] X2[U] ext Y[Bool] { }

  fun f() -> Void { let x = X2[Bool]() }
)");

// A method's "$" mock type is read by identity with "Self" substituted, before it is analysed. A bare defaulted
// template beside "Self" in its signature ("Str", a "use" of "Str[A=GlobalAlloc]" through the prelude) must still be
// filled with its defaults there, as it is anywhere else: it once read as "Str[A=A]", and crashed the compiler.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_method_naming_self_and_a_use_of_a_defaulted_template, R"(
  cls Serializer { }
  sup Serializer {
    !public
    !abstract_method
    fun save(obj: &Self) -> Str { }
  }
  sup Str ext Serializer {
    fun save(obj: &Self) -> Str { ret obj.clone() }
  }

  fun f(s: &Str) -> Str { ret Str::save(s) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_method_naming_self_and_a_use_of_a_defaulted_template_as_a_parameter, R"(
  cls Serializer { }
  sup Serializer {
    !public
    !abstract_method
    fun load(str: Str) -> Self { }
  }
  sup Str ext Serializer {
    fun load(str: Str) -> Self { ret str }
  }

  fun f(s: Str) -> Str { ret Str::load(s) }
)");

// The same shape for a template declared here, named bare without a "use".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_method_naming_self_and_a_defaulted_template, R"(
  cls Foo[A=Bool] { }
  cls Serializer { }
  sup Serializer {
    !public
    !abstract_method
    fun save(obj: &Self) -> Foo[Bool] { }
  }
  sup Foo ext Serializer {
    fun save(obj: &Self) -> Foo { ret Foo() }
  }

  fun f(x: &Foo) -> Foo[Bool] { ret Foo::save(x) }
)");

// Blanket "ext"s of one class under unordered constraints clash only at a type meeting both. Every type is checked,
// including those whose identity "TypeRef::Of" gives no type for: one naming "Self" ("Ord[Rhs=Self]"), a template over
// its own parameters ("Var[Variants]"), and "!" (which meets a constraint by its own blocks only, not as a value fits
// anywhere): each once met every constraint, so this was E60 in every program.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_blanket_extensions_under_unordered_constraints, R"(
  cls A { }
  sup A {
    !public
    !abstract_method
    fun a(&self) -> Bool { }
  }
  cls B { }
  sup B {
    !public
    !abstract_method
    fun b(&self) -> Bool { }
  }
  cls X { }
  sup X {
    !public
    !abstract_method
    fun x(&self) -> Bool { }
  }
  sup [T: A] T ext X { fun x(&self) -> Bool { ret true } }
  sup [T: B] T ext X { fun x(&self) -> Bool { ret false } }

  cls C { }
  sup C ext A { fun a(&self) -> Bool { ret true } }

  fun f(c: &C) -> Bool { ret c.x() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_blanket_extensions_under_unordered_constraints_both_met,
  SppSuperimpositionDoubleExtensionError, R"(
  cls A { }
  cls B { }
  cls X { }
  sup [T: A] T ext X { }
  sup [T: B] T ext X { }

  cls C { }
  sup C ext A { }
  sup C ext B { }
)");

// A block parameter only a call binds may be a pack, of types or comp values, as a single one may: the block is attached
// as written, not made an instance with nothing bound (whose methods' "$" mocks, named through the type the block is
// over, did not resolve there: E26 on "$take").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_call_bound_type_pack, R"(
  cls Counter { !public n: S32 }
  cls Taker[T] { }
  sup [T] Taker[T] {
    !public !abstract_method
    fun take(&self, x: T) -> Void { }
  }
  sup [..Ts] Counter ext Taker[Tup[Ts]] {
    fun take(&self, x: Tup[Ts]) -> Void { }
  }

  fun f() -> Void {
    let c = Counter(n=0)
    c.take((1, true))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_call_bound_comp_pack, R"(
  cls Counter { !public n: S32 }
  cls Tags[cmp ..ns: U32] { }
  cls Taker[T] { }
  sup [T] Taker[T] {
    !public !abstract_method
    fun take(&self, x: T) -> Void { }
  }
  sup [cmp ..ns: U32] Counter ext Taker[Tags[ns]] {
    fun take(&self, x: Tags[ns]) -> Void { }
  }

  fun f() -> Void {
    let c = Counter(n=0)
    c.take(Tags[1_u32, 2_u32]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_call_bound_comp_param_grows_super_unused, R"(
  cls Tr[A] { }
  cls Box[cmp n: USize] { }
  sup [cmp n: USize, cmp m: USize] Box[n] ext Tr[Box[n + m]] { }

  fun f() -> Void {
    let a = Box[2_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_call_bound_comp_param_grows_output, R"(
  cls Box[cmp n: USize] { }
  sup [cmp n: USize, cmp m: USize] Box[n] ext std::ops::add::Add[Box[m], Box[n + m]] {
    fun add(self, that: Box[m]) -> Box[n + m] { ret Box[n + m]() }
  }

  fun f() -> Void {
    let c: Box[5_uz] = Box[2_uz]() + Box[3_uz]()
    let d: Box[6_uz] = c + Box[1_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_valid_call_bound_type_param_grows_output, R"(
  cls Wrap[A] { }
  sup [A, B] Wrap[A] ext std::ops::add::Add[Wrap[B], Wrap[(A, B)]] {
    fun add(self, that: Wrap[B]) -> Wrap[(A, B)] { ret Wrap[(A, B)]() }
  }

  fun f() -> Void {
    let a = Wrap[S32]() + Wrap[Bool]()
    let b: Wrap[((S32, Bool), Str)] = a + Wrap[Str]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeExtensionAst,
  test_invalid_call_bound_comp_param_grows_output_wrong_type,
  SppTypeMismatchError, R"(
  cls Box[cmp n: USize] { }
  sup [cmp n: USize, cmp m: USize] Box[n] ext std::ops::add::Add[Box[m], Box[n + m]] {
    fun add(self, that: Box[m]) -> Box[n + m] { ret Box[n + m]() }
  }

  fun f() -> Void {
    let c: Box[4_uz] = Box[2_uz]() + Box[3_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  SupHeaderOnQuery,
  test_valid_header_naming_a_class_whose_default_is_a_std_type, R"(
  cls Bx[T, U = Vec[T]] {
    !public a: T
    !public b: U
  }
  cls Tr[Q] { }
  cls I { }
  sup I ext Tr[Bx[U32]] { }
  fun f[X: Tr[Bx[U32]]](x: X) -> U32 { ret 4_u32 }
  fun g() -> U32 { ret f(I()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  SupHeaderOnQuery,
  test_valid_self_in_a_method_of_a_block_naming_a_value, R"(
  cls Bx[T, cmp n: U32] { !public a: T }
  cmp fun four() -> U32 { ret 4_u32 }
  sup [T] Bx[T, four()] {
    !public fun size(&self, that: &Self) -> U32 { ret 4_u32 }
  }
  fun g(a: &Bx[U32, 4_u32], b: &Bx[U32, 4_u32]) -> U32 { ret a.size(b) }
)");
