#include "test_macros.hpp"

// Superimposition shapes that are legal but rarely written: a blanket block over every type, the same with a
// constraint, blanket extensions, and blocks whose pattern is a variadic pack. Each one exercises pattern matching and
// generic binding at the edge of what "SupPatternApplies" has to answer, and several have broken before - a blanket
// "sup [T] T" is appended to every scope's candidate list, including the dummy scope of a generic parameter.
//
// A bare "sup [T] T { }" is covered by "AstSupPrototypeFunctionsAst.test_valid_sup_prototype_functions_onto_generic_type"
// and "TestSpecialization.test_blanket_specialization", and "sup [X: A] C ext B[X]" by
// "TestAstGenericConstraints.test_valid_ext_constraint", so they are not repeated here.

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_blanket_sup_with_constraint, R"(
  sup [T: Copy] T {
    !public fun copy_only(&self) -> S32 { ret 1 }
  }

  fun f() -> Void {
    let x = 1.copy_only()
  }
)");

// The constraint has to gate the blanket, not decorate it: a type that does not satisfy "Copy" never gets the method.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNicheSuperimpositions,
  test_blanket_sup_with_constraint_excludes_non_conforming,
  SppIdentifierUnknownError, R"(
  cls NotCopy { }

  sup [T: Copy] T {
    !public fun copy_only(&self) -> S32 { ret 1 }
  }

  fun f() -> Void {
    let x = NotCopy()
    let y = x.copy_only()
  }
)");

// A blanket extension confers the extended type's methods on everything, so the method is reached through the "ext".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_blanket_sup_extension, R"(
  cls Other { }

  sup Other {
    !public fun from_other(&self) -> S32 { ret 7 }
  }

  sup [T] T ext Other { }

  fun f() -> Void {
    let x = 1.from_other()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_blanket_sup_extension_with_constraint, R"(
  cls Other { }

  sup Other {
    !public fun from_other(&self) -> S32 { ret 7 }
  }

  sup [T: Copy] T ext Other { }

  fun f() -> Void {
    let x = 1.from_other()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNicheSuperimpositions,
  test_blanket_sup_extension_with_constraint_excludes_non_conforming,
  SppIdentifierUnknownError, R"(
  cls Other { }

  sup Other {
    !public fun from_other(&self) -> S32 { ret 7 }
  }

  cls NotCopy { }

  sup [T: Copy] T ext Other { }

  fun f() -> Void {
    let x = NotCopy()
    let y = x.from_other()
  }
)");

// The extended type names the very parameter the blanket binds, so every type is extended by a different instantiation.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_blanket_sup_extension_generic_of_itself, R"(
  cls Other[T] { }

  sup [T] T ext Other[T] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_blanket_sup_extension_generic_of_itself_with_constraint, R"(
  cls Other[T] { }

  sup [T: Copy] T ext Other[T] { }
)");

// One pack, named on both sides: the elements bound by the pattern are the ones the extension is instantiated over.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_variadic_sup_same_pack_on_both_sides, R"(
  cls Type1[..T] { }
  cls Type2[..T] { }

  sup [..T] Type2[T] {
    !public fun tagged(&self) -> S32 { ret 3 }
  }

  sup [..T] Type1[T] ext Type2[T] { }

  fun f() -> Void {
    let x = Type1[S32, Bool]()
    let y = x.tagged()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_variadic_sup_same_pack_on_both_sides_with_constraint, R"(
  cls Type1[..T] { }
  cls Type2[..T] { }

  sup [..T: Copy] Type1[T] ext Type2[T] { }
)");

// Two packs, only one of which the pattern binds: "U" is fixed by the extension rather than by the type matched.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_variadic_sup_two_distinct_packs, R"(
  cls Type1[..T] { }
  cls Type2[..U] { }

  sup [..U] Type2[U] {
    !public fun tagged(&self) -> S32 { ret 5 }
  }

  sup [..T, ..U] Type1[T] ext Type2[U] { }

  fun f() -> Void {
    let x = Type1[S32]()
  }
)");

// A constraint asking what the type being matched extends is answered by what is
// attached so far, and asked again once more is: the order the blocks are
// written in makes no difference.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_blanket_sup_that_needs_a_later_one, R"(
  cls A { }
  cls D { }
  cls B { }
  sup B { !public fun b(&self) -> U32 { ret 2_u32 } }
  cls C { }
  sup C { !public fun c(&self) -> U32 { ret 3_u32 } }
  cls Foo { }
  sup Foo ext A { }
  sup Foo ext D { }
  sup [T: B and D] T ext C { }
  sup [T: A and D] T ext B { }
  fun f(x: &Foo) -> U32 { ret x.b() + x.c() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_blanket_sup_that_needs_an_earlier_one, R"(
  cls A { }
  cls D { }
  cls B { }
  sup B { !public fun b(&self) -> U32 { ret 2_u32 } }
  cls C { }
  sup C { !public fun c(&self) -> U32 { ret 3_u32 } }
  cls Foo { }
  sup Foo ext A { }
  sup Foo ext D { }
  sup [T: A and D] T ext B { }
  sup [T: B and D] T ext C { }
  fun f(x: &Foo) -> U32 { ret x.b() + x.c() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_blanket_sups_above_what_they_need, R"(
  cls A { }
  cls D { }
  cls B { }
  sup B { !public fun b(&self) -> U32 { ret 2_u32 } }
  cls C { }
  sup C { !public fun c(&self) -> U32 { ret 3_u32 } }
  cls Foo { }
  sup [T: B and D] T ext C { }
  sup [T: A and D] T ext B { }
  sup Foo ext A { }
  sup Foo ext D { }
  fun f(x: &Foo) -> U32 { ret x.b() + x.c() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_blanket_sup_that_needs_one_through_another_type, R"(
  cls A { }
  cls D { }
  cls B { }
  sup B { !public fun b(&self) -> U32 { ret 2_u32 } }
  cls C { }
  sup C { !public fun c(&self) -> U32 { ret 3_u32 } }
  cls Foo { }
  cls W[T] { !public t: T }
  sup [T: C and D] W[T] ext B { }
  sup [T: B and D] T ext C { }
  sup [T: A and D] T ext B { }
  sup Foo ext A { }
  sup Foo ext D { }
  fun f(x: &W[Foo]) -> U32 { ret x.b() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNicheSuperimpositions,
  test_invalid_blanket_sup_whose_constraint_is_never_met,
  SppIdentifierUnknownError, R"(
  cls A { }
  cls D { }
  cls B { }
  sup B { !public fun b(&self) -> U32 { ret 2_u32 } }
  cls C { }
  sup C { !public fun c(&self) -> U32 { ret 3_u32 } }
  cls Foo { }
  sup Foo ext A { }
  sup [T: B and D] T ext C { }
  sup [T: A and D] T ext B { }
  fun f(x: &Foo) -> U32 { ret x.c() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNicheSuperimpositions,
  test_invalid_blanket_sups_that_only_justify_each_other,
  SppIdentifierUnknownError, R"(
  cls A { }
  cls D { }
  cls B { }
  sup B { !public fun b(&self) -> U32 { ret 2_u32 } }
  cls C { }
  sup C { !public fun c(&self) -> U32 { ret 3_u32 } }
  cls Foo { }
  sup Foo ext A { }
  sup [T: C and A] T ext B { }
  sup [T: B and A] T ext C { }
  fun f(x: &Foo) -> U32 { ret x.b() }
)");

// A header naming a value a call gives is worked out when its block is matched.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_sup_over_a_type_naming_a_call, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  sup Box[Bool, own(3_u32)] { !public fun hi(&self) -> U32 { ret 7_u32 } }
  fun f(x: &Box[Bool, 4_u32]) -> U32 { ret x.hi() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_sup_over_an_alias_naming_a_call, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  type A = Box[Bool, own(3_u32)]
  sup A { !public fun me(self) -> Self { ret self } }
  fun f(x: Box[Bool, 4_u32]) -> Box[Bool, 4_u32] { ret x.me() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_super_class_naming_a_call_that_meets_a_constraint, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  cls Tag { }
  sup Tag { !public fun tag(&self) -> U32 { ret 6_u32 } }
  sup [T: Fr[4_u32]] T ext Tag { }
  cls Holder[T: Fr[4_u32]] { !public t: T }
  fun f(h: &Holder[Foo]) -> U32 { ret h.t.fr() + h.t.tag() }
  sup Foo ext Fr[own(3_u32)] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_super_class_whose_value_needs_the_type_itself, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  sup U32 ext Fr[own(3_u32)] { }
  fun f(x: U32) -> U32 { ret x.fr() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_headers_whose_values_share_a_function, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  cmp fun up(k: U32) -> U32 {
    let b = Box[U32, 1_u32](a=k)
    ret b.a + 1_u32
  }
  sup Box[Bool, up(3_u32)] { !public fun hi(&self) -> U32 { ret 7_u32 } }
  sup Box[U32, up(0_u32)] { !public fun late(&self) -> U32 { ret 8_u32 } }
  fun f(x: &Box[Bool, 4_u32], y: &Box[U32, 1_u32]) -> U32 { ret x.hi() + y.late() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestNicheSuperimpositions,
  test_valid_header_whose_value_needs_another_header, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  sup Foo ext Fr[Box[Bool, 4_u32](a=true).hi()] { }
  sup Box[Bool, own(3_u32)] { !public cmp fun hi(&self) -> U32 { ret 7_u32 } }
  fun f(x: &Foo) -> U32 { ret x.fr() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNicheSuperimpositions,
  test_invalid_super_class_whose_value_needs_itself,
  SppCompTimeConstantError, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  sup Foo ext Fr[Foo().fr()] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestNicheSuperimpositions,
  test_invalid_header_whose_value_is_another,
  SppIdentifierUnknownError, R"(
  cmp fun own(k: U32) -> U32 { ret k + 1_u32 }
  cls Box[T, cmp n: U32] { !public a: T }
  cls Fr[cmp n: U32] { }
  sup [cmp n: U32] Fr[n] { !public fun fr(&self) -> U32 { ret n } }
  cls Foo { }
  sup Box[Bool, own(3_u32)] { !public fun hi(&self) -> U32 { ret 7_u32 } }
  fun f(x: &Box[Bool, 5_u32]) -> U32 { ret x.hi() }
)");
