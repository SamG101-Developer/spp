#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_valid_superimposition_extension_type_statement_diff_levels, R"(
  cls A { }
  sup A {
    !public type X = std::number::S32
  }

  cls B { }
  sup B ext A {
    !public type X = std::string::Str
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_invalid_superimposition_extension_type_statement_same_levels,
  SppIdentifierDuplicateError, R"(
  cls A { }
  sup A {
    !public type X = std::number::S32
  }

  sup A {
    !public type X = std::string::Str
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_valid_superimposition_extension_type_statement_same_levels_via_inheritance, R"(
  cls B { }
  sup B {
    !public type X = std::number::S32
  }

  cls C { }
  sup C {
    !public type X = std::string::Str
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_invalid_superimposition_extension_type_statement_same_levels_via_inheritance_with_ambiguous_access_1,
  SppAmbiguousMemberAccessError, R"(
  cls B { }
  sup B {
    !public type X = std::number::S32
  }

  cls C { }
  sup C {
    !public type X = std::string::Str
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }

  fun f() -> std::void::Void {
    let x: A::X
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_invalid_superimposition_extension_type_statement_same_levels_via_inheritance_with_ambiguous_access_2,
  SppAmbiguousMemberAccessError, R"(
  cls B { }
  sup B {
    !public type X = std::number::S32
  }

  cls C { }
  sup C {
    !public type X = std::string::Str
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }

  fun f() -> std::void::Void {
    let x = A::X()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_valid_superimposition_extension_type_statement_same_levels_via_inheritance_with_unique_override, R"(
  cls B { }
  sup B {
    !public type X = std::number::S32
  }

  cls C { }
  sup C {
    !public type X = std::string::Str
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }
  sup A {
    type X = std::boolean::Bool
  }

  fun f() -> std::void::Void {
    let x = A::X()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_valid_superimposition_extension_cmp_statement_diff_levels, R"(
  cls A { }
  sup A {
    !public cmp x: std::number::S32 = 123
  }

  cls B { }
  sup B ext A {
    !public cmp x: std::number::S32 = 456
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_invalid_superimposition_extension_cmp_statement_diff_levels_diff_types,
  SppSuperimpositionExtensionCmpStatementInvalidError, R"(
  cls A { }
  sup A {
    !public cmp x: std::number::S32 = 123
  }

  cls B { }
  sup B ext A {
    !public cmp x: &std::string_view::StrView = "hello world"
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_invalid_superimposition_extension_cmp_statement_same_levels,
  SppIdentifierDuplicateError, R"(
  cls A { }
  sup A {
    !public cmp x: std::number::S32 = 123
  }

  sup A {
    !public cmp x: &std::string_view::StrView = "hello world"
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_valid_superimposition_extension_cmp_statement_same_levels_via_inheritance, R"(
  cls B { }
  sup B {
    !public cmp x: std::number::S32 = 123
  }

  cls C { }
  sup C {
    !public cmp x: &std::string_view::StrView = "hello world"
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_invalid_superimposition_extension_cmp_statement_same_levels_via_inheritance_with_ambiguous_access_1,
  SppAmbiguousMemberAccessError, R"(
  cls B { }
  sup B {
    !public cmp x: std::number::USize = 123_uz
  }

  cls C { }
  sup C {
    !public cmp x: std::boolean::Bool = true
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }

  fun f() -> std::void::Void {
    let x = A::x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_valid_superimposition_extension_cmp_statement_same_levels_via_extension_with_unique_override_same_type, R"(
  cls B { }
  sup B {
    !public cmp x: std::number::U64 = 123_u64
  }

  cls C { }
  sup C {
    !public cmp x: std::number::U64 = 456_u64
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }
  sup A {
    !public cmp x: std::number::U64 = 789_u64
  }

  fun f() -> std::void::Void {
    let x = A::x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_valid_superimposition_same_named_methods_are_not_conflicting_constants, R"(
  cls B { }
  sup B {
    !public fun m(&self) -> std::number::U64 { ret 1_u64 }
  }

  cls C { }
  sup C {
    !public fun m(&self, k: std::boolean::Bool) -> std::boolean::Bool { ret k }
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_invalid_superimposition_extension_cmp_statement_same_levels_via_extension_with_unique_override_diff_types,
  SppSuperimpositionExtensionCmpStatementInvalidError, R"(
  cls B { }
  sup B {
    !public cmp x: std::number::USize = 123_uz
  }

  cls C { }
  sup C {
    !public cmp x: std::boolean::Bool = true
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }
  sup A {
    cmp x: std::number::U64 = 123_u64
  }

  fun f() -> std::void::Void {
    let x = A::x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupClsAttr,
  test_valid_superimposition_extension_cls_attr_statement_diff_levels, R"(
  cls A {
    !public a: std::number::S32
  }

  cls B {
    !public a: std::string::Str
  }

  sup B ext A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupClsAttr,
  test_invalid_superimposition_extension_cls_attr_statement_same_levels,
  SppIdentifierDuplicateError, R"(
  cls A {
    a: std::number::S32
    a: std::string::Str
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupClsAttr,
  test_valid_superimposition_extension_cls_attr_statement_same_levels_via_inheritance, R"(
  cls B {
    !public a: std::number::S32
  }

  cls C {
    !public a: std::string::Str
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupClsAttr,
  test_invalid_superimposition_extension_cls_attr_statement_same_levels_via_inheritance_with_ambiguous_access,
  SppAmbiguousMemberAccessError, R"(
  cls B {
    !public a: std::number::S32
  }

  cls C {
    !public a: std::string::Str
  }

  cls A { }
  sup A ext B { }
  sup A ext C { }

  fun f() -> std::void::Void {
    let x = A().a
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupClsAttr,
  test_valid_superimposition_extension_cls_attr_statement_same_levels_via_inheritance_with_unique_override, R"(
  cls B {
    !public a: std::number::S32
  }

  cls C {
    !public a: std::string::Str
  }

  cls A {
    !public a: std::boolean::Bool
  }

  sup A ext B { }
  sup A ext C { }

  fun f() -> std::void::Void {
    let obj = A()
    let x = obj.a
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupFunction,
  test_invalid_superimposition_function_same_levels_identical_signature,
  SppFunctionPrototypeConflictError, R"(
  cls A { }
  sup A {
    !public fun f(&self) -> std::void::Void { }
  }

  sup A {
    !public fun f(&self) -> std::void::Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupFunction,
  test_invalid_superimposition_function_same_block_identical_signature,
  SppFunctionPrototypeConflictError, R"(
  cls A { }
  sup A {
    !public fun f(&self) -> std::void::Void { }
    !public fun f(&self) -> std::void::Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupFunction,
  test_valid_superimposition_function_same_levels_different_signature, R"(
  cls A { }
  sup A {
    !public fun f(&self) -> std::void::Void { }
  }

  sup A {
    !public fun f(&self, a: std::boolean::Bool) -> std::void::Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupFunction,
  test_invalid_superimposition_coroutine_same_levels_identical_signature,
  SppFunctionPrototypeConflictError, R"(
  cls A { }
  sup A {
    !public cor c(&self) -> std::generator::Gen[std::boolean::Bool] { }
  }

  sup A {
    !public cor c(&self) -> std::generator::Gen[std::boolean::Bool] { }
  }
)");

// Two blocks neither of whose constraints implies the other's both apply to "Foo[X]", which so has two "Y"s and no
// narrowest ("sup_attachment::SettleMemberClashes").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_invalid_unordered_blocks_both_applying,
  SppIdentifierDuplicateError, R"(
  cls A { }
  cls B { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Foo[T] { }
  sup [T: A] Foo[T] { type Y = S32 }
  sup [T: B] Foo[T] { type Y = Bool }

  fun f() -> Void { let a = Foo[X]() }
)");

// One rule for every member an instance reaches through several of its blocks at one level ("sup_attachment::
// SettleMemberClashes"): the narrowest block's is the instance's; none narrowest is an error, whether the blocks are
// equivalent or unordered, used or not.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_valid_narrower_block_type_shadows_the_wider, R"(
  cls A { }
  cls B { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Y { }
  sup Y ext A { }
  cls Foo[T] { }
  sup [T: A] Foo[T] { !public type Q = S32 }
  sup [T: A and B] Foo[T] { !public type Q = Bool }

  fun f() -> Void {
    let a: Foo[X]::Q = true
    let b: Foo[Y]::Q = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_invalid_wider_block_type_not_chosen,
  SppTypeMismatchError, R"(
  cls A { }
  cls B { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Foo[T] { }
  sup [T: A] Foo[T] { !public type Q = S32 }
  sup [T: A and B] Foo[T] { !public type Q = Bool }

  fun f() -> Void { let a: Foo[X]::Q = 1 }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_valid_unordered_blocks_one_applying, R"(
  cls A { }
  cls B { }
  cls Y { }
  sup Y ext A { }
  cls Foo[T] { }
  sup [T: A] Foo[T] { type Q = S32 }
  sup [T: B] Foo[T] { type Q = Bool }

  fun f() -> Void { let a = Foo[Y]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_invalid_equivalent_blocks,
  SppIdentifierDuplicateError, R"(
  cls Foo[T] { }
  sup [T] Foo[T] { type Q = S32 }
  sup [U] Foo[U] { type Q = Bool }
)");

// Members of two super classes at one depth are no blocks of the type's own, so they stay ambiguous.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupType,
  test_invalid_two_super_classes_declaring_one_type,
  SppAmbiguousMemberAccessError, R"(
  cls I1 { }
  sup I1 { !public type Item = S32 }
  cls I2 { }
  sup I2 { !public type Item = Bool }
  cls Foo { }
  sup Foo ext I1 { }
  sup Foo ext I2 { }

  fun f() -> Void { let a: Foo::Item = 1 }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_valid_narrower_block_cmp_shadows_the_wider, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize] Foo[n] { !public cmp k: USize = 1_uz }
  sup [cmp n: USize and n > 0_uz] Foo[n] { !public cmp k: USize = 2_uz }
  fun g[cmp m: USize and m == 2_uz]() -> Void { }

  fun f() -> Void { g[Foo[3_uz]::k]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupCmp,
  test_invalid_unordered_blocks_both_applying,
  SppIdentifierDuplicateError, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize and n > 2_uz] Foo[n] { cmp k: USize = 1_uz }
  sup [cmp n: USize and n < 9_uz] Foo[n] { cmp k: USize = 2_uz }

  fun f() -> Void { let a = Foo[5_uz]() }
)");

// A method of one signature in unordered blocks that both apply is an error at the instance, called or not.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestDuplicateMembers_SupFunction,
  test_invalid_unordered_blocks_both_applying_uncalled,
  SppFunctionPrototypeConflictError, R"(
  cls A { }
  cls B { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Foo[T] { }
  sup [T: A] Foo[T] { !public fun g(&self) -> Void { } }
  sup [T: B] Foo[T] { !public fun g(&self) -> Void { } }

  fun f() -> Void { let a = Foo[X]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupFunction,
  test_valid_unordered_blocks_settled_by_a_narrowest, R"(
  cls A { }
  cls B { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Foo[T] { }
  sup [T: A] Foo[T] { !public fun g(&self) -> S32 { ret 1 } }
  sup [T: B] Foo[T] { !public fun g(&self) -> S32 { ret 2 } }
  sup [T: A and B] Foo[T] { !public fun g(&self) -> S32 { ret 3 } }

  fun f() -> Void { let a = Foo[X]().g() }
)");

// Settled once every block is attached, so the order they are written in does not matter.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestDuplicateMembers_SupFunction,
  test_valid_extensions_settled_by_a_narrowest_whatever_the_order, R"(
  cls A { }
  cls B { }
  cls X { }
  sup X ext A { }
  sup X ext B { }
  cls Z { }
  cls Foo[T] { }
  sup [T: A] Foo[T] ext Z { }
  sup [T: B] Foo[T] ext Z { }
  sup [T: A and B] Foo[T] ext Z { }

  fun f() -> Void { let a = Foo[X]() }
)");
