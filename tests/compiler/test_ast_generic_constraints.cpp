#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_function_constraint_mismatch,
  SppFunctionCallNoValidSignaturesError, R"(
  cls A { }
  fun g[T: A](t: T) -> Void { }

  fun f() -> Void {
    g(123)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_function_constraint_multiple_mismatch,
  SppFunctionCallNoValidSignaturesError, R"(
  cls A { }
  cls B { }

  cls C { }
  sup C ext A { }
  fun g[T: A and B](t: T) -> Void { }

  fun f() -> Void {
    let c = C()
    g(c)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_function_constraint, R"(
  cls A { }
  fun g[T: A](t: T) -> Void {
  }

  fun f() -> Void {
    let a = A()
    g(a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_function_constraint_multiple, R"(
  cls A { }
  cls B { }

  cls C { }
  sup C ext A { }
  sup C ext B { }

  fun g[T: A and B](t: T) -> Void {
  }

  fun f() -> Void {
    let c = C()
    g(c)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_class_constraint_mismatch,
  SppGenericConstraintError, R"(
  cls A { }
  cls B[T: A] { }

  fun f() -> Void {
    let b = B[U32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_class_constraint_multiple_mismatch,
  SppGenericConstraintError, R"(
  cls A { }
  cls B { }

  cls C { }
  sup C ext A { }
  cls D[T: A and B] { }

  fun f() -> Void {
    let c = C()
    let d = D[C]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_class_constraint, R"(
  cls A { }
  cls B[T: A] { }

  fun f() -> Void {
    let a = A()
    let b = B[A]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_class_constraint_multiple, R"(
  cls A { }
  cls B { }

  cls C { }
  sup C ext A { }
  sup C ext B { }
  cls D[T: A and B] { }

  fun f() -> Void {
    let c = C()
    let d = D[C]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_alias_constraint_mismatch,
  SppGenericConstraintError, R"(
  cls A { }
  cls B[T: A] { }
  type C[U] = B[U]
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_alias_constraint, R"(
  cls A { }
  cls B[T: A] { }
  type C[U: A] = B[U]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_sup_constraint_mismatch,
  SppGenericConstraintError, R"(
  cls A { }
  cls B[T: A] { }
  sup [X] B[X] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_sup_constraint, R"(
  cls A { }
  cls B[T: A] { }
  sup [X: A] B[X] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_ext_constraint_mismatch,
  SppGenericConstraintError, R"(
  cls A { }
  cls B[T: A] { }
  cls C { }
  sup [X] C ext B[X] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_ext_constraint, R"(
  cls A { }
  cls B[T: A] { }
  cls C { }

  sup [X: A] C ext B[X] { }
)");

// A "sup" block's parameters reach the target's by the arguments it writes ("B[S, T]"), not by name: the block's "T"
// below is the class's "S", so the class's constraint on its "T" is checked against the block's "S".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_sup_constraint_swapped_names,
  SppGenericConstraintError, R"(
  cls A { }
  cls B[T: A, S] { }
  sup [S, T: A] B[S, T] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_sup_constraint_swapped_names, R"(
  cls A { }
  cls B[T: A, S] { }
  sup [S: A, T] B[S, T] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_ext_constraint_swapped_names,
  SppGenericConstraintError, R"(
  cls A { }
  cls B[T: A, S] { }
  cls C[T, S] { }
  sup [S, T: A] C[S, T] ext B[S, T] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_ext_constraint_swapped_names, R"(
  cls A { }
  cls B[T: A, S] { }
  cls C[T, S] { }
  sup [S: A, T] C[T, S] ext B[S, T] { }
)");

// A comp parameter's constraint is its type: the class's "n" is the block's "m".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_sup_comp_param_renamed, R"(
  cls A[cmp n: USize] { }
  sup [cmp m: USize] A[m] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_sup_function_for_constraint_mismatch,
  SppIdentifierUnknownError, R"(
  cls A[T] { }

  sup [T: Copy] A[T] {
    !public fun my_function(&self) -> Void { }
  }

  fun f() -> Void {
    let a = A[Str]()
    a.my_function()  # invalid; Str is not Copy
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_sup_function_for_constraint,
  R"(
  cls A[T] { }

  sup [T: Copy] A[T] {
    !public fun my_function(&self) -> Void { }
  }

  fun f() -> Void {
    let a = A[U32]()
    a.my_function()  # valid; U32 is Copy
  }
)");

// A variadic parameter stands for however many arguments were left, so its constraint describes each of them rather
// than the pack they were collected into. Nothing exercised that path before: every constraint test above binds one
// argument to one parameter, and the variadic case was read as a question about the tuple holding the pack - which a
// "sup [..Ts: Copy] Tup[Ts] ext Copy" answers with the very impl the constraint exists to gate.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_variadic_constraint_all_satisfy, R"(
  cls A[..Ts] { }

  sup [..Ts: Copy] A[Ts] {
    !public fun my_function(&self) -> Void { }
  }

  fun f() -> Void {
    let a = A[U32, Bool]()
    a.my_function()
  }
)");

// One element that does not satisfy it is enough to reject the pack. Declared on the class rather than on a "sup",
// because an unsatisfied "sup" constraint means that superimposition simply does not apply - the method is then not
// found, which is a weaker thing to assert than the constraint itself being enforced.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_variadic_constraint_one_element_fails,
  SppGenericConstraintError, R"(
  cls NotCopy { }
  cls A[..Ts: Copy] { }

  fun f() -> Void {
    let a = A[U32, NotCopy]()
    std::mem::ops::drop(a)
  }
)");

// ...including when it is the only element, which is the shape a single-argument pack takes, and the one most easily
// confused with the bare argument the check used to be handed.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_variadic_constraint_single_element_fails,
  SppGenericConstraintError, R"(
  cls NotCopy { }
  cls A[..Ts: Copy] { }

  fun f() -> Void {
    let a = A[NotCopy]()
    std::mem::ops::drop(a)
  }
)");

// An empty pack has nothing to violate the constraint, so it satisfies it. Written against a function, because that
// is where an empty pack arises on its own - a call that gives the variadic parameter no arguments at all.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_variadic_constraint_empty_pack, R"(
  fun g[..Ts: Copy](..a: Ts) -> Void { }

  fun f() -> Void {
    g()
  }
)");

// A variadic function generic is the same rule on the call side.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_variadic_function_constraint_one_element_fails,
  SppFunctionCallNoValidSignaturesError, R"(
  cls NotCopy { }

  fun g[..Ts: Copy](..a: Ts) -> Void { }

  fun f() -> Void {
    g(1, NotCopy())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_constraint_naming_another_generic_mismatch,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Wrap[T] { }
  fun g[U, P: Wrap[U]](p: P) -> Void { }
  fun f() -> Void {
    g(5_s32)
  }
)");

// A constraint with its arguments written ("Add[S32]", which is "Add[Rhs=S32, Ret=Self]") is met by a type
// superimposing it with its defaults ("S32 ext Add", "Add[Rhs=Self, Ret=Self]"): "Self" on both sides is the type
// checked (open-bugs.md #53).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_constraint_with_arguments_met_by_a_sup_with_self_defaults, R"(
  fun f[T: std::ops::add::Add[S32]](x: T) -> Void {
  }

  fun g() -> Void {
    f(1_s32)
  }
)");

// ...but not by one superimposing it over other arguments.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_constraint_with_arguments_not_met_by_a_sup_with_other_arguments,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T: std::ops::add::Add[U8]](x: T) -> Void {
    std::mem::ops::drop(x)
  }

  fun g() -> Void {
    f(1_s32)
  }
)");

// A method's constraint naming its sup block's generic ("Eq[K]") is met by a
// type superimposing it with its defaults ("U64 ext Eq", "Eq[Rhs=Self]"):
// constraint inference reads a super class's "Self" as the type matched
// ("UnifyInHierarchy"), so it does not reject "Q = K" before the constraint
// is checked.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_method_constraint_naming_a_sup_generic_met_by_a_sup_with_self_defaults, R"(
  cls Holder[K] { !public k: K }
  sup [K] Holder[K] {
    !public fun find[Q: std::ops::eq::Eq[K]](&self, q: &Q) -> Void { }
  }

  fun f() -> Void {
    let h = Holder[U64](k=1_u64)
    h.find(&5_u64)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_method_constraint_naming_a_sup_generic_not_met,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Holder[K] { !public k: K }
  sup [K] Holder[K] {
    !public fun find[Q: std::ops::eq::Eq[K]](&self, q: &Q) -> Void { }
  }

  fun f() -> Void {
    let h = Holder[U64](k=1_u64)
    h.find(&true)
  }
)");

// The same through a user class, with no std types involved.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_method_constraint_naming_a_sup_generic_met_by_a_user_sup_with_self_defaults, R"(
  cls Tag[X=Self] { }
  cls Mk { }
  sup Mk ext Tag { }
  cls Holder[K] { !public k: K }
  sup [K] Holder[K] {
    !public fun find[Q: Tag[K]](&self, q: &Q) -> Void { }
  }

  fun f() -> Void {
    let h = Holder[Mk](k=Mk())
    h.find(&Mk())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_method_constraint_naming_a_sup_generic_not_met_by_a_user_sup_with_self_defaults,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Tag[X=Self] { }
  cls Mk { }
  sup Mk ext Tag { }
  cls Holder[K] { !public k: K }
  sup [K] Holder[K] {
    !public fun find[Q: Tag[K]](&self, q: &Q) -> Void { }
  }

  fun f() -> Void {
    let h = Holder[U64](k=1_u64)
    h.find(&Mk())
  }
)");

// A generic inferred through a constraint met by a sup with "Self" defaults
// is the type matched ("K = Mk"), not the "Self" the sup was written with
// (once read in the callee as "$f").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_generic_inferred_through_a_constraint_met_by_a_sup_with_self_defaults, R"(
  cls Tag[X=Self] { }
  cls Mk { }
  sup Mk ext Tag { }
  fun g[K, Q: Tag[K]](q: &Q) -> Opt[K] { ret None }

  fun f() -> Void {
    let k: Opt[Mk] = g(&Mk())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_generic_inferred_through_a_constraint_met_by_a_sup_with_self_defaults_used_as_another_type,
  SppTypeMismatchError, R"(
  cls Tag[X=Self] { }
  cls Mk { }
  sup Mk ext Tag { }
  fun g[K, Q: Tag[K]](q: &Q) -> Opt[K] { ret None }

  fun f() -> Void {
    let k: Opt[U64] = g(&Mk())
  }
)");

// A receiver reaching a block over its super class with "Self" defaults
// binds that block's generic to itself.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_receiver_reaching_a_block_over_a_sup_with_self_defaults, R"(
  cls Tag[X=Self] { }
  sup [X] Tag[X] {
    !public fun get(&self) -> Opt[X] { ret None }
  }
  cls Mk { }
  sup Mk ext Tag { }

  fun f() -> Void {
    let x: Opt[Mk] = Mk().get()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_receiver_reaching_a_block_over_a_sup_with_self_defaults_used_as_another_type,
  SppTypeMismatchError, R"(
  cls Tag[X=Self] { }
  sup [X] Tag[X] {
    !public fun get(&self) -> Opt[X] { ret None }
  }
  cls Mk { }
  sup Mk ext Tag { }

  fun f() -> Void {
    let x: Opt[U64] = Mk().get()
  }
)");

// A constraint is met through a sup block whose generic only its super class
// names ("sup [T] Mk ext Tag[T]" makes "Mk" a "Tag[U64]"): the generic is
// solved from the constraint ("UnifySuperClsFreeGns").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_constraint_met_by_a_sup_whose_generic_only_its_super_class_names, R"(
  cls Tag[X] { }
  cls Box[T] { }
  cls Mk { }
  sup [T] Mk ext Tag[Box[T]] { }
  fun g[Q: Tag[Box[U64]]](q: &Q) -> Void { }

  fun f() -> Void {
    g(&Mk())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_constraint_not_met_by_a_sup_whose_generic_only_its_super_class_names_of_another_shape,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Tag[X] { }
  cls Box[T] { }
  cls Mk { }
  sup [T] Mk ext Tag[Box[T]] { }
  fun g[Q: Tag[U64]](q: &Q) -> Void { }

  fun f() -> Void {
    g(&Mk())
  }
)");

// The generic solved meets its own constraints.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_constraint_met_by_a_sup_whose_super_class_only_generic_meets_its_constraints, R"(
  cls Tag[X] { }
  cls Box[T] { }
  cls Mk { }
  sup [T: Copy] Mk ext Tag[Box[T]] { }
  fun g[Q: Tag[Box[U64]]](q: &Q) -> Void { }

  fun f() -> Void {
    g(&Mk())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_constraint_not_met_by_a_sup_whose_super_class_only_generic_misses_its_constraints,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Tag[X] { }
  cls Box[T] { }
  cls Mk { }
  sup [T: Copy] Mk ext Tag[Box[T]] { }
  fun g[Q: Tag[Box[Str]]](q: &Q) -> Void { }

  fun f() -> Void {
    g(&Mk())
  }
)");

// The same in a method's constraint naming its sup block's generic.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_method_constraint_naming_a_sup_generic_met_by_a_sup_whose_generic_only_its_super_class_names, R"(
  cls Tag[X] { }
  cls Mk { }
  sup [T: Copy] Mk ext Tag[T] { }
  cls Holder[K] { !public k: K }
  sup [K] Holder[K] {
    !public fun find[Q: Tag[K]](&self, q: &Q) -> Void { }
  }

  fun f() -> Void {
    let h = Holder[U64](k=1_u64)
    h.find(&Mk())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_method_constraint_naming_a_sup_generic_not_met_by_a_sup_whose_generic_misses_its_constraints,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Tag[X] { }
  cls Mk { }
  sup [T: Copy] Mk ext Tag[T] { }
  cls Holder[K] { !public k: K }
  sup [K] Holder[K] {
    !public fun find[Q: Tag[K]](&self, q: &Q) -> Void { }
  }

  fun f() -> Void {
    let h = Holder[Str](k=Str::from("a"))
    h.find(&Mk())
  }
)");

// The std shape: "sup [A: Alloc] StrView ext Eq[Str[A]]" meets "Eq[Str]", in
// a free function and in a method over "K = Str".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_constraint_met_by_a_sup_over_an_allocator_generic_super_class, R"(
  cls AllocGeneric { }
  sup [A: std::allocator::Alloc] AllocGeneric ext std::ops::eq::Eq[Str[A]] {
    fun eq(&self, that: &Str[A]) -> Bool { ret true }
  }
  fun g[Q: std::ops::eq::Eq[Str]](q: &Q, k: &Str) -> Bool { ret q.eq(k) }

  cls Holder[K] { !public k: K }
  sup [K] Holder[K] {
    !public fun find[Q: std::ops::eq::Eq[K]](&self, q: &Q) -> Void { }
  }

  fun f() -> Void {
    let s = Str::from("x")
    let b = g(&AllocGeneric(), &s)
    let h = Holder[Str](k=Str::from("a"))
    h.find(&AllocGeneric())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_constraint_not_met_by_a_sup_over_an_allocator_generic_super_class_of_another_type,
  SppFunctionCallNoValidSignaturesError, R"(
  cls AllocGeneric { }
  sup [A: std::allocator::Alloc] AllocGeneric ext std::ops::eq::Eq[Str[A]] {
    fun eq(&self, that: &Str[A]) -> Bool { ret true }
  }
  fun g[Q: std::ops::eq::Eq[Bool]](q: &Q) -> Void { }

  fun f() -> Void {
    g(&AllocGeneric())
  }
)");

// A generic inferred through such a constraint is not the sup block's own
// generic: "Tag[T]" fits any "K", so "K" is not inferred (once "Opt[T]").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_generic_inferred_through_a_sup_whose_generic_only_its_super_class_names,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Tag[X] { }
  cls Mk { }
  sup [T] Mk ext Tag[T] { }
  fun g[K, Q: Tag[K]](q: &Q) -> Opt[K] { ret None }

  fun f() -> Void {
    let k: Opt[U64] = g(&Mk())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_generic_given_for_a_constraint_met_by_a_sup_whose_generic_only_its_super_class_names, R"(
  cls Tag[X] { }
  cls Mk { }
  sup [T] Mk ext Tag[T] { }
  fun g[K, Q: Tag[K]](q: &Q) -> Opt[K] { ret None }

  fun f() -> Void {
    let k: Opt[U64] = g[U64](&Mk())
  }
)");

// Todo (open-bugs.md #68): a match that solves generics on both sides at
// once: "Pair[S32, T]" (T the sup block's own) against "Pair[K, U64]" (K the
// call's) binds "K = S32" and "T = U64". "UnifyInHierarchy" solves one side at
// a time, so neither direction fits, and the call is E78.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  DISABLED_test_valid_generic_inferred_through_a_sup_whose_generic_only_its_super_class_names_both_sides_solved, R"(
  cls Pair[A, B] { }
  cls Mk { }
  sup [T] Mk ext Pair[S32, T] { }
  fun g[K, Q: Pair[K, U64]](q: &Q) -> Opt[K] { ret None }

  fun f() -> Void {
    let k: Opt[S32] = g(&Mk())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_generic_inferred_through_a_sup_whose_generic_only_its_super_class_names_both_sides_misses_constraints,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Pair[A, B] { }
  cls Mk { }
  sup [T: Copy] Mk ext Pair[S32, T] { }
  fun g[K, Q: Pair[K, Str]](q: &Q) -> Opt[K] { ret None }

  fun f() -> Void {
    let k: Opt[S32] = g(&Mk())
  }
)");

// A variant pattern's member that breaks a constraint is not the one taken: the next member is tried. Constraints
// moved to the end of the match (2026-12-21), so the first member of the right shape won, and "T" bound to
// "Vec[S32]" failed "Copy" (E78), or the wrong "T" was inferred (E71).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_variant_member_breaking_a_constraint_is_skipped, R"(
  fun f[T: std::copy::Copy](x: T or Vec[T]) -> Void { }

  fun test_fn() -> Void {
    f(Vec[S32]::new())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_variant_member_breaking_a_constraint_is_skipped_for_inference, R"(
  fun g[T: std::copy::Copy](x: T or Vec[T], y: T) -> Void { }

  fun test_fn() -> Void {
    g(Vec[S32]::new(), 1_s32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_variant_member_breaking_a_constraint_is_skipped_beside_a_pack, R"(
  fun f[T: std::copy::Copy, ..Rest](x: T or Rest) -> Void { }

  fun test_fn() -> Void {
    let v: Str or U8 = 1_u8
    f(v)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_variant_member_meeting_a_constraint_directly, R"(
  fun f[T: std::copy::Copy](x: T or Vec[T]) -> Void { }

  fun test_fn() -> Void {
    f(1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_no_variant_member_meets_a_constraint,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T: std::copy::Copy](x: T or Vec[T]) -> Void { }

  fun test_fn() -> Void {
    f(Vec[Str]::new())
  }
)");

// A default "Self" in a constraint ("Ret=Self" of "Add[T]") is the type that
// implements it, "T": not the enclosing sup block's type, which "Self" is
// there ("S32: Add[Rhs=S32, Ret=Box[S32]]" failed, E51/E78 on the call).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_sup_constraint_with_a_default_self_is_the_implementer, R"(
  cls Box[T] {
    val: T
  }

  sup [T: std::ops::add::Add[T]] Box[T] {
    !public fun total(&self) -> Void { }
  }

  fun f(b: Box[S32]) -> Void {
    b.total()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_sup_constraint_with_a_default_self_unmet,
  SppIdentifierUnknownError, R"(
  cls Box[T] {
    val: T
  }

  sup [T: std::ops::add::Add[T]] Box[T] {
    !public fun total(&self) -> Void { }
  }

  fun f(b: Box[Bool]) -> Void {
    b.total()
  }
)");

// Outside a sup block there is no enclosing "Self": the default's is the
// implementer here too.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_free_function_constraint_with_a_default_self_is_the_implementer, R"(
  fun total[T: std::ops::add::Add[T]](a: T) -> Void { }

  fun f() -> Void {
    total(1_s32)
  }
)");

// Both defaults "Self" ("T: Add" is "Add[Rhs=Self, Ret=Self]"), as std's
// "Complex" is constrained.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_sup_constraint_with_only_default_selves, R"(
  cls Box[T] {
    val: T
  }

  sup [T: std::ops::add::Add] Box[T] {
    !public fun total(&self) -> Void { }
  }

  fun f(b: Box[S32]) -> Void {
    b.total()
  }
)");

// Todo (red): a "Self" written in a sup block's constraint is the block's type
// ("Box[S32]" here), but it is keyed open, as a default's is, so it is read as
// the implementer ("S32: Like[S32]") and the block never attaches (E26). It
// needs resolving to the enclosing type where the constraint is analysed
// ("GenericParameterTypeConstraintsAst"); doing that with "SubstituteSelf"
// there made std E109 on "Ord[Rhs=Self]".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  DISABLED_test_valid_sup_constraint_with_a_written_self_is_the_enclosing_type, R"(
  cls Box[T] {
    val: T
  }

  cls Like[U] { }

  sup S32 ext Like[Box[S32]] { }

  sup [T: Like[Self]] Box[T] {
    !public fun like(&self) -> Void { }
  }

  fun f(b: Box[S32]) -> Void {
    b.like()
  }
)");

// A chain is implied by its pairs, each on its own.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstGenericConstraints,
  test_valid_chain_implied_by_its_halves, R"(
  fun f[cmp k: U32 and 0_u32 < k < 4_u32]() -> U32 { ret k }
  fun h[cmp k: U32 and k > 0_u32 and k < 4_u32]() -> U32 { ret f[k]() }
  fun g() -> U32 { ret h[3_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstGenericConstraints,
  test_invalid_chain_with_one_half_implied,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[cmp k: U32 and 0_u32 < k < 4_u32]() -> U32 { ret k }
  fun h[cmp k: U32 and k > 0_u32]() -> U32 { ret f[k]() }
  fun g() -> U32 { ret h[3_u32]() }
)");
