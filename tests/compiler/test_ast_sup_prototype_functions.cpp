#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_invalid_sup_prototype_functions_unknown_type,
  SppIdentifierUnknownError, R"(
  sup A {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_invalid_sup_prototype_functions_unconstrained_generic_parameter_1,
  SppSuperimpositionUnconstrainedGenericParameterError, R"(
  cls Point {
    x: std::bignum::bigint::BigInt
    y: std::bignum::bigint::BigInt
  }

  sup [T] Point { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_invalid_sup_prototype_functions_unconstrained_generic_parameter_2,
  SppSuperimpositionUnconstrainedGenericParameterError, R"(
  cls Point[T] {
    x: T
    y: T
  }

  sup [T, U] Point[T] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_invalid_sup_prototype_functions_optional_generic_parameter,
  SppSuperimpositionOptionalGenericParameterError, R"(
  cls Point[T] {
    x: T
    y: T
  }

  sup [T=Bool] Point[T] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_onto_generic_type, R"(
  sup [T] T {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_invalid_superimposition_functions_type_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  cls A { }
  sup &mut A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_invalid_superimposition_functions_type_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  cls A { }
  sup &A { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions, R"(
  cls A { }
  sup A {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_multiple_blocks_same_type, R"(
  cls A { }

  sup A {
    fun f(&self) -> Void { }
  }

  sup A {
    fun g(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_on_builtin_type, R"(
  sup Bool {
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_generic_fallthrough_explicit, R"(
  cls BaseClass[T] { }
  sup [T] BaseClass[T] {
    !public
    fun f(&self) -> T { ret T() }
  }

  fun f() -> Void {
    let x = BaseClass[Bool]()
    let mut y = x.f()
    y = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_generic_fallthrough_implicit, R"(
  cls BaseClass[T] { !public a: T }
  sup [T] BaseClass[T] {
    !public
    fun f(&self) -> T { ret T() }
  }

  fun f() -> Void {
    let x = BaseClass(a=false)
    let mut y = x.f()
    y = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_in_an_array_argument, R"(
  cls A[cmp xs: [U64; 2_uz]] { }
  sup [cmp n: U64] A[[n, 2_u64]] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_in_a_repeated_array_argument, R"(
  cls A[cmp xs: [U64; 2_uz]] { }
  sup [cmp n: U64] A[[n; 2_uz]] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_in_an_object_argument, R"(
  cls A[cmp o: Opt[U64]] { }
  sup [cmp n: U64] A[Some(val=n)] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_in_a_call_argument, R"(
  cmp fun f(x: U64) -> U64 { ret x }
  cls A[cmp v: U64] { }
  sup [cmp n: U64] A[f(n)] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_in_a_postfix_operand, R"(
  cls A[cmp v: Bool] { }
  sup [cmp b: Bool] A[b.not] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_in_a_tuple_argument, R"(
  cls A[cmp t: (U64, U64)] { }
  sup [cmp n: U64] A[(n, 1_u64)] {
    !public
    fun get(&self) -> U64 { ret n }
  }

  fun f() -> Void {
    let a = A[(5_u64, 1_u64)]()
    let v = a.get()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_inferred_through_an_array_argument, R"(
  cls A[cmp xs: [U64; 2_uz]] { }
  sup [cmp n: U64] A[[n, 2_u64]] {
    !public
    fun get(&self) -> U64 { ret n }
  }

  fun f() -> Void {
    let a = A[[1_u64, 2_u64]]()
    let v = a.get()
  }
)");

// Todo (red): as for an array, an object comp value is keyed "Opaque" by its spelling, so "Some(val=n)" never unifies
//  with "Some(val=1_u64)" (E26).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_inferred_through_an_object_argument, R"(
  cls A[cmp o: Opt[U64]] { }
  sup [cmp n: U64] A[Some(val=n)] {
    !public
    fun get(&self) -> U64 { ret n }
  }

  fun f() -> Void {
    let a = A[Some(val=1_u64)]()
    let v = a.get()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AstSupPrototypeFunctionsAst,
  test_valid_sup_prototype_functions_comp_parameter_inferred_through_a_repeated_array_argument, R"(
  cls A[cmp xs: [U64; 2_uz]] { }
  sup [cmp n: U64] A[[n; 2_uz]] {
    !public
    fun get(&self) -> U64 { ret n }
  }

  fun f() -> Void {
    let a = A[[1_u64, 1_u64]]()
    let v = a.get()
  }
)");

// Todo (red): clash blame must not follow module order. Two sup blocks in two
// modules declare one method; the conflict (E23) blames the block written later
// (by module path, then position: "sup_attachment::WrittenBefore"), whichever
// module is compiled first. The harness compiles one "main.spp" and has no hook
// to set the order modules are attached in, so this can't run yet: it needs
// both modules ("src/a.spp", "src/b.spp") compiled in both orders, checking each
// time that the primary block underlines "b.spp"'s "f".
TEST(AstSupPrototypeFunctionsAst, DISABLED_test_invalid_method_clash_blames_the_later_block_in_any_module_order) {
  [[maybe_unused]] constexpr auto main_spp = R"(
  cls A { }
  fun main() -> Void { }
)";
  [[maybe_unused]] constexpr auto a_spp = R"(
  sup main::A {
    !public
    fun f(&self) -> Void { }
  }
)";
  [[maybe_unused]] constexpr auto b_spp = R"(
  sup main::A {
    !public
    fun f(&self) -> Void { }
  }
)";
  GTEST_FAIL() << "Needs a way to compile a project's modules in a set order (see module-order-failures).";
}

// A block is filed by its name alone, before its header is worked out.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSupBlockFiledByName,
  test_valid_over_an_alias_of_an_alias, R"(
  type X = A
  type Y = X
  cls A { }
  sup Y { !public fun go(&self) -> U32 { ret 1_u32 } }
  fun f() -> Void {
    let a = A()
    let n = a.go()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSupBlockFiledByName,
  test_valid_over_a_full_path, R"(
  cls A { }
  sup main::A { !public fun go(&self) -> U32 { ret 1_u32 } }
  fun f() -> Void {
    let a = A()
    let n = a.go()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSupBlockFiledByName,
  test_valid_over_an_alias_naming_a_value, R"(
  cmp fun two() -> U32 { ret 2_u32 }
  type X = B[two()]
  cls B[cmp n: U32] { }
  sup X { !public fun go(&self) -> U32 { ret 1_u32 } }
  fun f() -> Void {
    let b = B[2_u32]()
    let n = b.go()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSupBlockFiledByName,
  test_invalid_over_an_alias_naming_another_value,
  SppIdentifierUnknownError, R"(
  cmp fun two() -> U32 { ret 2_u32 }
  type X = B[two()]
  cls B[cmp n: U32] { }
  sup X { !public fun go(&self) -> U32 { ret 1_u32 } }
  fun f() -> Void {
    let b = B[3_u32]()
    let n = b.go()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSupBlockFiledByName,
  test_valid_over_a_tuple_shorthand, R"(
  cls W { }
  sup (U32, W) { !public fun go(&self) -> U32 { ret 1_u32 } }
  fun f() -> Void {
    let b = (1_u32, W())
    let n = b.go()
  }
)");

// Nothing here reads the types, so each declaration checks its own blocks.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSupBlocksNothingReads,
  test_invalid_double_extension,
  SppSuperimpositionDoubleExtensionError, R"(
  cls A { }
  cls B { }
  sup A ext B { }
  sup A ext B { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSupBlocksNothingReads,
  test_invalid_cyclic_extension,
  SppSuperimpositionCyclicExtensionError, R"(
  cls A { }
  cls B { }
  sup A ext B { }
  sup B ext A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSupBlocksNothingReads,
  test_invalid_duplicate_constant,
  SppIdentifierDuplicateError, R"(
  cls A { }
  sup A { cmp n: U32 = 1_u32 }
  sup A { cmp n: U32 = 2_u32 }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSupBlocksNothingReads,
  test_invalid_clash_only_in_an_instance_a_header_names,
  SppSuperimpositionDoubleExtensionError, R"(
  cls P[T, U] { }
  cls B { }
  cls C { }
  cls D[T] { }
  sup [T] P[T, U32] ext B { }
  sup [T] P[U32, T] ext B { }
  sup C ext D[P[U32, U32]] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSupBlocksNothingReads,
  test_invalid_header_naming_a_bad_value_no_type_matches,
  SppIdentifierUnknownError, R"(
  cmp fun bad(a: U32) -> U32 { ret nope }
  cls G[cmp n: U32] { }
  sup G[bad(1_u32)] { }
)");
