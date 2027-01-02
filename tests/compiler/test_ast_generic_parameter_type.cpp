#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_required,
  R"(
  fun f[T]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_optional,
  R"(
  fun f[T = Bool]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_variadic,
  R"(
  fun f[..T: Bool]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_optional_generic_default,
  R"(
  fun f[T = Vec[Bool]]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_constraint_with_convention,
  SppSecondClassBorrowViolationError, R"(
  fun f[T: &Copy]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_optional_unknown_default,
  SppIdentifierUnknownError, R"(
  fun f[T = Unknown]() -> Void { }
)");

// A closed default is checked against its parameter's constraints where it is declared, as a comp default is against
// its constraint: an error even if nothing uses it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_class_default_breaks_constraint,
  SppGenericConstraintError, R"(
  cls A { }
  cls Foo[T: A = Bool] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_function_default_breaks_constraint,
  SppGenericConstraintError, R"(
  cls A { }
  fun f[T: A = Bool]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_method_default_breaks_constraint,
  SppGenericConstraintError, R"(
  cls A { }
  cls C { }
  sup C {
    fun f[T: A = Bool](&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_alias_default_breaks_constraint,
  SppGenericConstraintError, R"(
  cls A { }
  cls Box[T] { }
  type B[T: A = Bool] = Box[T]
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_default_meets_constraint, R"(
  cls A { }
  cls X { }
  sup X ext A { }
  cls Foo[T: A = X] { }

  fun f() -> Void {
    let x = Foo()
  }
)");

// A default naming another parameter, or checked against a constraint that does, is checked at each use instead.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_default_naming_another_parameter, R"(
  cls A { }
  cls Box[U] { }
  cls Foo[U, T: A = Box[U]] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_default_against_a_constraint_naming_another_parameter, R"(
  cls Add2[R] { }
  cls Foo[U, T: Add2[U] = S32] { }
)");

// A constraint written through an alias is the instance it names, not the template the alias links: its scope is read
// once every alias is resolved ("sup_attachment::AttachGnConstraintScopes"). Read before then, "T: S32" met "S64" (the
// template "SizedInteger" every instance meets), so "f1[T: S32]" and "f1[T: S64]" conflicted, and a method of the
// constraint returned its template's unbound parameter.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_overloads_by_aliased_constraints, R"(
  fun f1[T: S32]() -> Void { }
  fun f1[T: S64]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_generic_meeting_another_instance_of_an_aliased_template,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T: S64](t: T) -> Void { }
  fun g[T: S32](t: T) -> Void { f(t) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_member_of_a_constraint_through_an_alias, R"(
  cls Pair[A, B] { a: A }
  type PB = Pair[S32, Bool]
  sup [A, B] Pair[A, B] { !public fun first(self) -> A { ret self.a } }
  fun g[T: PB](t: T) -> S32 { ret t.first() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeAst,
  test_valid_member_of_a_constraint_through_a_generic_alias_instance, R"(
  cls Pair[A, B] { a: A }
  type PairOf[T] = Pair[T, T]
  type PS = PairOf[S32]
  sup [A, B] Pair[A, B] { !public fun first(self) -> A { ret self.a } }
  fun g[T: PS](t: T) -> S32 { ret t.first() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeAst,
  test_invalid_concrete_argument_against_an_aliased_constraint,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Pair[A, B] { !public a: A
    !public b: B }
  type PB = Pair[S32, Bool]
  fun need[T: PB](t: T) -> Void { }
  fun f() -> Void { need(Pair[Bool, Bool](a=true, b=true)) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_invalid_defaults_need_each_other,
  SppCompTimeConstantError, R"(
  cls Ma[T = Mb] { }
  cls Mb[R = Ma] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_invalid_default_needs_itself,
  SppCompTimeConstantError, R"(
  cls Ma[T = Ma] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_invalid_defaults_need_each_other_through_three,
  SppCompTimeConstantError, R"(
  cls Ma[T = Mb] { }
  cls Mb[R = Mc] { }
  cls Mc[Q = Ma] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_invalid_defaults_need_each_other_through_an_alias,
  SppCompTimeConstantError, R"(
  type X = Mb
  cls Ma[T = X] { }
  cls Mb[R = Ma] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_valid_default_names_its_class_with_the_argument_given, R"(
  cls Node[T = Node[U8]] { }
  fun f(a: Node) -> Void { }
  fun g() -> Void { f(Node()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_valid_defaults_name_each_other_with_the_arguments_given, R"(
  cls Ma[T = Mb[U8]] { }
  cls Mb[R = Ma[U8]] { }
  fun f(a: Ma, b: Mb) -> Void { }
  fun g() -> Void { f(Ma(), Mb()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_invalid_defaults_need_each_other_through_an_alias_below,
  SppCompTimeConstantError, R"(
  cls Ma[T = X] { }
  cls Mb[R = Ma] { }
  type X = Mb
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_invalid_defaults_need_each_other_through_an_alias_argument,
  SppCompTimeConstantError, R"(
  type X = Mb
  cls Ma[T = Vec[X]] { }
  cls Mb[R = Ma] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_valid_default_names_an_alias_with_the_argument_given, R"(
  type X = Mb[U32]
  cls Ma[T = X] { }
  cls Mb[R = Ma] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_valid_constraint_names_a_class_whose_default_names_it, R"(
  cls Mb[Q: Foo] { }
  cls Ma[T = Mb[I]] { }
  cls Foo[D = Ma] { }
  cls I { }
  sup I ext Foo { }
)");


SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_valid_constraints_name_each_others_classes, R"(
  cls Ma[T: Mb[U32]] { }
  cls Mb[Q: Ma[I]] { }
  cls I { }
  sup I ext Mb[U32] { }
  sup U32 ext Ma[I] { }
  fun g() -> Void { let a = Ma[I]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_valid_constraint_names_a_class_whose_default_names_it_below, R"(
  cls Foo[D = Ma] { }
  cls Ma[T = Mb[I]] { }
  cls Mb[Q: Foo] { }
  cls I { }
  sup I ext Foo { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterTypeDefaultOnQuery,
  test_invalid_constraints_name_each_others_classes_and_one_is_not_met,
  SppGenericConstraintError, R"(
  cls Ma[T: Mb[U32]] { }
  cls Mb[Q: Ma[I]] { }
  cls I { }
  sup I ext Mb[U32] { }
  fun g() -> Void { let a = Ma[I]() }
)");

// Nothing uses these, so only the declaration's own analysis finds the mistake.

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_type_default,
  SppIdentifierUnknownError, R"(
  cls A[T = Nope] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_type_constraint,
  SppIdentifierUnknownError, R"(
  cls A[T: Nope] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_comp_type,
  SppIdentifierUnknownError, R"(
  cls A[cmp n: Nope] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_name_in_comp_constraint,
  SppIdentifierUnknownError, R"(
  cls A[cmp n: U32 and nope > 1_u32] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_borrowed_type_constraint,
  SppSecondClassBorrowViolationError, R"(
  cls A[T: &Str] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_borrowed_comp_type,
  SppSecondClassBorrowViolationError, R"(
  cls A[cmp n: &U32] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_constraint_on_a_function,
  SppIdentifierUnknownError, R"(
  fun f[T: Nope]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_constraint_on_a_sup,
  SppIdentifierUnknownError, R"(
  cls A[T] { }
  sup [T: Nope] A[T] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_default_on_an_alias,
  SppIdentifierUnknownError, R"(
  type V[T = Nope] = Vec[T]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_constraint_on_a_local_alias,
  SppIdentifierUnknownError, R"(
  fun f() -> Void { type M[T: Nope] = Vec[T] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  DeclarationNothingQueries,
  test_invalid_unknown_constant_type,
  SppIdentifierUnknownError, R"(
  cmp k: Nope = 4_u32
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterReadOnQuery,
  test_valid_sups_told_apart_by_comp_constraints, R"(
  sup [cmp a: U32, cmp b: U32 and b > a] Fx[a] ext Fr[Fx[b]] { }
  sup [cmp a: U32, cmp b: U32 and b < a] Fx[a] ext Fr[Fx[b]] { }
  cls Fx[cmp n: U32] { }
  cls Fr[T] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterReadOnQuery,
  test_valid_default_naming_self, R"(
  cls Bx[T] { }
  cls A[T = Bx[Self]] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterReadOnQuery,
  test_valid_constraint_default_is_self, R"(
  cls Co[R = Self] { }
  cls P { }
  sup P ext Co { }
  cls A[T: Co] { }
  fun f(a: A[P]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterReadOnQuery,
  test_valid_method_constraint_naming_self, R"(
  cls Co[R] { }
  cls P { }
  sup P ext Co[P] { }
  sup P { !public fun m[T: Co[Self]](&self, t: T) -> Void { } }
  fun f() -> Void { P().m(P()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterReadOnQuery,
  test_valid_self_default_on_a_method, R"(
  cls P { }
  sup P { !public fun f[T = Self](&self) -> Void { } }
  fun g() -> Void { P().f() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterReadOnQuery,
  test_valid_self_default_meets_a_constraint, R"(
  cls Co { }
  cls P { }
  sup P ext Co { }
  sup P { !public fun f[T: Co = Self](&self) -> Void { } }
  fun g() -> Void { P().f() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterReadOnQuery,
  test_invalid_self_default_does_not_meet_a_constraint,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Co { }
  cls P { }
  sup P { !public fun f[T: Co = Self](&self) -> Void { } }
  fun g() -> Void { P().f() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  GenericParameterReadOnQuery,
  test_valid_self_default_is_the_type_called_on, R"(
  cls P { }
  cls Bx[T] { }
  sup P { !public fun f[T = Bx[Self]](&self) -> T { ret T() } }
  fun g() -> Void { let x: Bx[P] = P().f() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  GenericParameterReadOnQuery,
  test_invalid_self_default_on_a_free_function,
  SppIdentifierUnknownError, R"(
  fun f[T = Self]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  UseStatementOfItself,
  test_invalid_import_of_its_own_name,
  SppIdentifierUnknownError, R"(
  use main::kk
)");
