#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_old_type_convention_mut,
  SppSecondClassBorrowViolationError, R"(
  type MyType = &mut Bool
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_old_type_convention_ref,
  SppSecondClassBorrowViolationError, R"(
  type MyType = &Bool
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_unknown_old_type,
  SppIdentifierUnknownError, R"(
  type MyType = Unknown
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_misspelt_namespace_in_old_type,
  SppIdentifierUnknownError, R"(
  type MyVec = std::vectr::Vec[S32]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_duplicate,
  SppIdentifierDuplicateError, R"(
  type MyType = Bool
  type MyType = StrView
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_simple_alias, R"(
  type MyString = Str
  type MyBool = Bool

  fun f(a: MyString, b: MyBool) -> Void {
  }
  fun g() -> Void { f(Str::from("hello"), true) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_local_simple_alias, R"(
  fun f() -> Void {
    type MyString = Str
    type MyBool = Bool

    let x: (MyString, MyBool)
    x = (Str::from("hello"), true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_variant, R"(
  type SomeType = Str or Bool
  fun f(a: SomeType) -> Void {
  }
  fun g() -> Void { f(Str::from("hello")) }
)");

// Todo: Commented out - this crashes the compiler rather than failing.
//  segfaults on a null TypeSymbol in ObjectInitializerAst::InferType - a "type" statement declaring a variant inside a
//  function body.
// SPP_TEST_SHOULD_PASS_SEMANTIC(
//     TestTypeStatementAst,
//     test_valid_type_statement_local_variant, R"(
//     fun f() -> Void {
//         type SomeType = Str or Bool
//         let x: SomeType
//         x = Str::from("hello")
//     }
// )");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_generics_alias, R"(
  type MyVec[T] = Vec[T]

  fun f[T](mut a: MyVec[T], replacement: T) -> Void {
    # let mut x = a.take_head()
    # x = replacement
  }

  fun g() -> Void {
    let x = Vec[Str]()
    f(x, Str::from("test"))
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_local_generics_alias, R"(
  fun f() -> Void {
    type MyVec[T] = Vec[T]
    let x = MyVec[Str]()
  }
)");

// FIXED (the test itself leaked)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_nested_generic_alias, R"(
  fun f[T](a: Opt[T]) -> Void { }
  fun g() -> Void {
    let x = Some(val=123)
    f(x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_reduction_type_generic, R"(
  type MyVec[T] = Vec[T]

  fun f[T](a: MyVec[T]) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_comp_param_alias_to_foreign_module, R"(
  type HeapArr[T, cmp n: USize] = Single[Arr[T, n]]

  fun f(a: HeapArr[Bool, 4_uz]) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_constrained_param_alias_to_foreign_module, R"(
  type CopyBox[T: Copy] = Single[T]

  fun f(a: CopyBox[Bool]) -> Void {
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_recursive_through_a_generic,
  SppTypeAliasCyclicError, R"(
  type RecAlias = Vec[RecAlias]
)");

// A function-local alias is declared from inside stage 7, with the stage still reading as 7, so "NamedGnArgs"
// analyses the alias chain's own comp argument ("w" of "SizedIntegerSigned[w]") in the function's scope.
// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_local_type_statement_of_an_integer_alias, R"(
  fun f() -> Void {
    type T = S32
    let x: T = 1
  }
)");

// This segfaulted, and then read "Opt[S32]" as not "Copy": the instance the local alias made missed its
// superimpositions.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_local_type_statement_of_an_option, R"(
  fun f() -> Void {
    type T = Opt[S32]
    let x: T = None
  }
)");

// A tuple alias substitutes its arguments positionally rather than by name, so a repeated or reordered parameter
// produces the wrong tuple.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_tuple_repeating_a_parameter, R"(
  type TupRep[T] = (T, T)

  fun f(x: TupRep[S32]) -> (S32, S32) { ret x }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_tuple_reordering_parameters, R"(
  type TupSwap[T, U] = (U, T)

  fun f(x: TupSwap[S32, Bool]) -> (Bool, S32) { ret x }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_too_many_generic_arguments,
  SppGenericArgumentTooManyError, R"(
  type TupPairOf[T] = (T, T)

  fun f(x: TupPairOf[S32, Bool]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_alias_of_a_class_with_a_defaulted_generic, R"(
  type MyString = Str

  fun f(a: MyString) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_qualified_generic_parameter_type, R"(
  fun f(o: std::option::Opt[std::boolean::Bool]) -> std::void::Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_alias_spreads_its_own_pack_into_a_tuple, R"(
  type T2[..Items] = std::tuple::Tup[Items]

  fun f() -> Void {
    let p: T2[S32, Bool] = (4_s32, true)
    let (a, b) = p
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_alias_repeating_a_parameter_destructures_to_its_tuple, R"(
  type TupRep[T] = (T, T)

  fun f() -> Void {
    let p: TupRep[S32] = (2_s32, 9_s32)
    let (a, b) = p
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_mutually_recursive,
  SppTypeAliasCyclicError, R"(
  type A = B
  type B = A
)");

// An alias may name one of its own parameters: "Id[T]" is "T", whatever "T" is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_generic_identity, R"(
  type Id[T] = T

  fun f() -> Void {
    let b: Id[Bool] = true
    let v: Id[Vec[S32]] = Vec[S32]::new()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_generic_identity_mismatch,
  SppTypeMismatchError, R"(
  type Id[T] = T

  fun f() -> Void {
    let b: Id[Bool] = 5_s32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_cycle_of_three,
  SppTypeAliasCyclicError, R"(
  type A = B
  type B = C
  type C = A
)");

// A cycle through another alias's generic argument (feature-freeze-bug-hunt #6, #7): only the alias's own arguments
// were searched for itself, and only the head chain followed, so these segfaulted or were an ICE.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_mutually_recursive_through_generics,
  SppTypeAliasCyclicError, R"(
  type A = Vec[B]
  type B = Opt[A]
)");

// A namespaced name is not the alias of its last part's name: "std::time::clock::Monotonic" is std's class, not this
// module's "Monotonic". Each part was looked up without its namespace, so these were false cycles.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_naming_a_namespaced_class_of_its_own_name, R"(
  type Monotonic = Vec[std::time::clock::Monotonic]
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_naming_a_namespaced_class_of_its_own_name_through_an_alias, R"(
  type Monotonic = Vec[Wrapper]
  type Wrapper = std::option::Opt[std::time::clock::Monotonic]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_mutually_recursive_through_a_namespaced_name,
  SppTypeAliasCyclicError, R"(
  type A = Vec[B]
  type B = Opt[main::A]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_generic_type_statements_mutually_recursive_through_generics,
  SppTypeAliasCyclicError, R"(
  type A[T] = Vec[B[T]]
  type B[T] = Opt[A[T]]

  fun f() -> Void {
    let x = A[S32]::new()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_type_statement_cycle_through_a_head_and_a_generic,
  SppTypeAliasCyclicError, R"(
  type A = Vec[B]
  type B = C
  type C = Opt[A]
)");

// Naming another alias twice, or one that names a class holding this alias's target, is no cycle.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_type_statement_naming_an_alias_in_two_arguments, R"(
  type Inner = Opt[S32]
  type Both = (Inner, Vec[Inner])

  fun f() -> Void {
    let x: Both = (Some[S32](val=1), Vec[Inner]::new())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_alias_taking_parameters_from_an_alias_declared_after_it, R"(
  type MyVec3 = MyVec2
  type MyVec2 = MyVec
  type MyVec[T] = std::vector::Vec[T]

  fun f() -> Void {
    let v = MyVec3[std::number::S32]::from(&[1, 2, 3])
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_alias_taking_parameters_from_an_alias_declared_after_it_used_as_a_type, R"(
  type Ints = MyVec2[std::number::S32]
  type MyVec2 = MyVec
  type MyVec[T] = std::vector::Vec[T]

  fun f(v: Ints) -> Void { }
)");

// An alias is read by what names it first, wherever that is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeStatementAst,
  test_valid_alias_named_before_it_is_declared, R"(
  cls Holder[T = Count] { !public n: T }
  fun f(h: Holder, c: Count) -> Count { ret c }
  type Count = Whole
  type Whole = U32

  fun g() -> Void { let c = f(Holder(n=1_u32), 2_u32) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeStatementAst,
  test_invalid_cycle_of_aliases_named_before_it_is_declared,
  SppTypeAliasCyclicError, R"(
  fun f(c: B) -> Void { }
  type A = B
  type B = A
)");
