#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_case_expression,
  SppInvalidPrimaryExpressionError, R"(
  fun f() -> Void {
    case Bool == 1 { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_else_branch_not_last,
  SppCaseBranchElseNotLastError, R"(
  fun f() -> Void {
    case 1 of {
      else { }
      == 2 { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_simple_comparison, R"(
  fun f() -> Void {
    case 1 of {
      == 1 { }
      == 2 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_simple_array_destructure, R"(
  fun f() -> Void {
    case [1, 2, 3] of {
      is [1, a, b] { }
      is [2, c, d] { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_simple_tuple_destructure, R"(
  fun f() -> Void {
    case (1, 2, 3) of {
      is (1, a, b) { }
      is (2, c, d) { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_else_case, R"(
  fun f(a: S32, b: S32) -> Void {
    let x = case a == 1 {
      "hello world"
    }
    else case b == 2 {
      "goodbye world"
    }
    else {
      "neither"
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_case_else_case,
  SppTypeMismatchError, R"(
  fun f(a: S32, b: S32) -> Void {
    let x = case a == 1 {
      "hello world"
    }
    else case b == 2 {
      123
    }
    else {
      false
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_comparison_multiple_values, R"(
  fun f() -> Void {
    case 1 of {
      == 1, 2, 3 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_comparison_ne, R"(
  fun f() -> Void {
    case 1 of {
      != 2 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_comparison_lt, R"(
  fun f() -> Void {
    case 1 of {
      < 2 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_comparison_le, R"(
  fun f() -> Void {
    case 1 of {
      <= 2 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_comparison_gt, R"(
  fun f() -> Void {
    case 1 of {
      > 2 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_comparison_ge, R"(
  fun f() -> Void {
    case 1 of {
      >= 2 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_pattern_guard, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: Point) -> Void {
    case p of {
      is Point(x, y) and x == 1 { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_pattern_guard_with_variant_narrowing, R"(
  fun f(p: Opt[Str]) -> Void {
    let x = Str::from("x")
    case p of {
      is Some[Str](val) and val == x {
      }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_pattern_guard_non_boolean,
  SppExpressionNotBooleanError, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: Point) -> Void {
    case p of {
      is Point(x, y) and x { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_missing_else_as_expression,
  SppCaseBranchMissingElseError, R"(
  fun f() -> Void {
    let x = case 1 of {
      == 1 { 1 }
      == 2 { 2 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_branch_type_mismatch,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let x = case 1 of {
      == 1 { 1 }
      else { "not a number" }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_of_form_else_case, R"(
  fun f() -> Void {
    let x = case 1 == 1 {
      "hello world"
    }
    else case 2 == 2 {
      "goodbye world"
    }
    else {
      "neither"
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_partial_move_in_pattern, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: Point) -> Void {
    let x = case p of {
      is Point(x, y=10) { x }
      is Point(x=10, y) { y }
      else {
        std::mem::ops::drop(p)
        0
      }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_ret_in_else_branch_assigned, R"(
  fun f() -> Void {
    let x = case true { 1 } else { ret }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_ret_in_first_branch_assigned, R"(
  fun f() -> Void {
    let x = case true { ret } else { 1 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_ret_in_every_branch_unassigned, R"(
  fun f() -> Void {
    case true { ret } else { ret }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_ret_in_else_branch_assigned_pattern_match, R"(
  fun f(o: Opt[S32]) -> S32 {
    let x = case o of {
      is Some[S32](val) { val }
      else { ret 0 }
    }
    ret x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_ret_in_else_branch_propagating_residual, R"(
  cls Err1 { }

  fun f() -> Res[S32, Err1] {
    let x = case true { 1 } else { ret Fail(err=Err1()) }
    ret Pass(val=x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_ret_in_else_branch_assigned_explicit_type, R"(
  fun f() -> Void {
    let x: S32 = case true { 1 } else { ret }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_branch_types_still_checked_when_none_terminate,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let x = case true { 1 } else { false }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_branch_types_still_checked_beside_a_terminating_branch,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let x = case 1 of {
      == 1 { 1 }
      == 2 { false }
      else { ret }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_surviving_branch_type_against_explicit_type,
  SppTypeMismatchError, R"(
  fun f() -> Void {
    let x: Bool = case true { 1 } else { ret }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_ret_value_in_branch_still_checked,
  SppTypeMismatchError, R"(
  fun f() -> Bool {
    let x = case true { 1 } else { ret 123 }
    ret true
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_mismatched_branch_values_in_statement_position_are_discarded, R"(
  fun f() -> Void {
    case 1 of {
      == 1 { 1 }
      else { "not a number" }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_mismatched_branch_values_in_statement_position_are_discarded_all_copy, R"(
  fun f() -> Void {
    case 1 of {
      == 1 { 1 }
      else { true }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_branch_non_void_in_statement_position, R"(
  fun f() -> Void {
    case 1 of {
      == 1 { 1 }
      else { 2 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_branches_naming_functions_into_a_function_type, R"(
  fun add_one(x: S32) -> S32 { ret x + 1 }
  fun sub_one(x: S32) -> S32 { ret x - 1 }

  fun f(b: Bool) -> S32 {
    let g: std::function::FunRef[(S32,), S32] = case b { add_one } else { sub_one }
    ret g(10)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_value_passed_straight_to_a_call, R"(
  fun g(s: &StrView) -> Void { }
  fun h(n: S32) -> Void { }

  fun f(b: Bool) -> Void {
    g(case b { "x" } else { "y" })
    h(case b { 1 } else { 2 })
  }
)");

// A guard's move holds on every path past its branch: where the guard never ran, the "case" drops the value
// instead, so after the "case" it is held on no path.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_move_in_pattern_guard_then_use,
  SppInconsistentlyInitializedMemoryUseError, R"(
  cls GuardL { }
  cls GuardP { !public a: S32 }

  sup GuardP ext std::copy::Copy { }

  fun eat(l: GuardL) -> Bool {
    let GuardL() = l
    ret true
  }

  fun f(p: GuardP) -> Void {
    let l = GuardL()
    case p of {
      is GuardP(a) and eat(l) { }
      else { }
    }
    let GuardL() = l
  }
)");

// Re-binding the subject's own name in a nested pattern segfaulted in codegen (the inner "val" shadows the subject).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_nested_case_rebinding_the_subject_name, R"(
  fun f(x: Opt[Opt[S32]]) -> S32 {
    ret case x of {
      is Some[Opt[S32]](val) {
        case val of {
          is Some[S32](val) { val }
          else { 0 }
        }
      }
      else { 0 }
    }
  }
)");

// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_every_branch_returns_as_last_statement, R"(
  fun f(c: Bool) -> S32 {
    case c { ret 1 } else { ret 2 }
  }
)");

// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_every_of_branch_returns_as_last_statement, R"(
  fun f(x: S32) -> S32 {
    case x of {
      == 1 { ret 1 }
      else { ret 2 }
    }
  }
)");

// The condition of the non-"of" form was never checked to be a "Bool", and reached codegen as a non-"i1" branch.
// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_non_boolean_condition_without_branches,
  SppExpressionNotBooleanError, R"(
  fun f(x: S32) -> Void {
    case x { }
  }
)");

// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_non_boolean_condition_with_else,
  SppExpressionNotBooleanError, R"(
  fun f(x: S32) -> S32 {
    ret case x { 1 } else { 2 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_short_pattern_form_yielding_a_non_boolean, R"(
  fun f(o: Opt[S32]) -> S32 {
    ret case o is Some[S32](..) { 1 } else { 0 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_short_pattern_form_that_cannot_fail_needs_no_else, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: Point) -> S32 {
    ret case p is Point(x, y) { x + y }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_short_pattern_form_that_can_fail_needs_an_else,
  SppCaseBranchMissingElseError, R"(
  fun f(o: Opt[S32]) -> S32 {
    ret case o is Some[S32](val) { val }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_else_after_short_pattern_form_that_cannot_fail,
  SppCaseBranchUnreachableError, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(p: Point) -> S32 {
    ret case p is Point(x, y) { x } else { 0 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_short_pattern_form_chained_with_else_case, R"(
  fun f(x: Opt[S32], y: Opt[S32]) -> S32 {
    ret case x is Some[S32](val) { val }
    else case y is Some[S32](val) { val }
    else { 0 }
  }
)");

// The short "case x is P(..)" form takes the subject on its match edge, as the "of" form does: moving the payload out
// moves "o" on that path, and the other path leaves it whole, so using it afterwards is a use of maybe-moved memory.
// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_short_pattern_form_payload_moved_then_subject_used,
  SppInconsistentlyInitializedMemoryUseError, R"(
  fun f(o: Opt[Str]) -> Void {
    case o is Some[Str](val) { std::mem::ops::drop(val) }
    std::mem::ops::drop(o)
  }
)");

// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_pattern_binds_the_same_name_twice,
  SppIdentifierDuplicateError, R"(
  cls DupP {
    !public x: S32
    !public y: S32
  }

  sup DupP ext std::copy::Copy { }

  fun f(p: DupP) -> Void {
    case p of {
      is DupP(x, y as x) { }
      else { }
    }
  }
)");

// A "case" with an "else", written as a statement in a loop body, was checked against the loop's own type (left in
// "AssignmentTargetType" for "exit" values) - a bogus E1, which crashed while being formatted.
// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_statement_with_else_in_an_infinite_loop, R"(
  fun f(c: Bool) -> Void {
    loop true {
      case c { } else { }
    }
  }
)");

// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_statement_with_else_in_a_returned_loop, R"(
  fun f(c: Bool) -> S32 {
    ret loop true {
      case c { } else { }
      exit 5
    }
  }
)");

// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_statement_with_else_before_a_blocks_value, R"(
  fun f(c: Bool) -> S32 {
    let x = {
      case c { } else { }
      5
    }
    ret x
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_move_in_pattern_guard_then_use_in_the_else_branch,
  SppInconsistentlyInitializedMemoryUseError, R"(
  cls GuardL2 { }
  cls GuardP2 { !public a: S32 }

  sup GuardP2 ext std::copy::Copy { }

  fun eat(l: GuardL2) -> Bool {
    let GuardL2() = l
    ret true
  }

  fun f(p: GuardP2) -> Void {
    let l = GuardL2()
    case p of {
      is GuardP2(a) and eat(l) { }
      else { let GuardL2() = l }
    }
  }
)");

// A destructure binding no part still needs the whole value there.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_destructure_of_maybe_moved_value,
  SppInconsistentlyInitializedMemoryUseError, R"(
  cls MaybeL { }

  fun eat(l: MaybeL) -> Void {
    let MaybeL() = l
  }

  fun f(b: Bool) -> Void {
    let l = MaybeL()
    case b { } else { eat(l) }
    let MaybeL() = l
  }
)");

// A guard may move a value nothing after it uses (a "FunMov" predicate called in the guard).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_move_in_pattern_guard,
  R"(
  fun filter[T, P: FunMov[(&T,), Bool]](o: Opt[T], mut pred: P) -> Opt[T] {
    ret case o of {
      is Some(&val) and pred(val) { o }
      else { None }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_move_in_pattern_guard_of_a_later_branch,
  R"(
  cls GuardL3 { }

  fun eat(l: GuardL3) -> Bool {
    let GuardL3() = l
    ret true
  }

  fun f(x: Opt[S32]) -> Void {
    let l = GuardL3()
    case x of {
      is None() { }
      is Some(val) and eat(l) { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_move_in_pattern_guard_then_reassign,
  R"(
  cls GuardL4 { }

  fun eat(l: GuardL4) -> Bool {
    let GuardL4() = l
    ret true
  }

  fun f(x: Opt[S32]) -> Void {
    let mut l = GuardL4()
    case x of {
      is Some(val) and eat(l) { }
      else { }
    }
    l = GuardL4()
    let GuardL4() = l
  }
)");

// A guard moving nothing carries nothing: what checking its branch's patterns did stays in that branch.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_pattern_guard_moving_nothing_after_nested_pattern,
  R"(
  cls GuardPoint {
    !public x: S32
    !public y: S32
  }
  cls GuardDirVec {
    !public point: GuardPoint
    !public dir: S32
  }

  fun f() -> Void {
    let d = GuardDirVec(point=GuardPoint(x=1, y=2), dir=4)
    case d of {
      is GuardDirVec(point=GuardPoint(x=1, y=2), dir=4) and false { }
      is GuardDirVec(point=GuardPoint(x, ..), ..) { }
    }
  }
)");

// Nor can a guard move the subject: a later comparison pattern reads it without a check of its own.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_move_of_subject_in_pattern_guard,
  SppPatternGuardMovesValueError, R"(
  fun eat(t: (Str, S32)) -> Bool { ret false }

  fun f(t: (Str, S32)) -> Void {
    case t of {
      is (_, 1) and eat(t) { }
      else { }
    }
  }
)");

// A pattern's binding is still a part of the subject until the branch is taken: a guard cannot move it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_move_of_pattern_binding_in_pattern_guard,
  SppPatternGuardMovesValueError, R"(
  cls GuardL5 { }

  fun eat(l: GuardL5) -> Bool {
    let GuardL5() = l
    ret true
  }

  fun f(o: Opt[GuardL5]) -> Void {
    case o of {
      is Some(val) and eat(val) { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_pattern_guard_borrowing_a_value, R"(
  cls GuardL3 { }
  cls GuardP3 { !public a: S32 }

  sup GuardP3 ext std::copy::Copy { }

  fun peek(l: &GuardL3) -> Bool { ret true }

  fun f(p: GuardP3) -> Void {
    let l = GuardL3()
    case p of {
      is GuardP3(a) and peek(&l) { }
      else { }
    }
    let GuardL3() = l
  }
)");

// Exhaustiveness: a "case" that matches every value of its subject needs no "else" ("pattern_solver::Solve"), and a
// branch after every value is matched can never run, so it is an error.

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_exhaustive_variant_case_as_an_expression_without_else, R"(
  fun f(x: Opt[S32]) -> S32 {
    let n = case x of {
      is Some[S32](val) { val }
      is None() { 0 }
    }
    ret n
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_variant_case_missing_a_member_without_else,
  SppCaseBranchMissingElseError, R"(
  cls A { }
  cls B { }
  cls C { }

  fun f(x: A or B or C) -> S32 {
    let n = case x of {
      is A() { 1 }
      is B() { 2 }
    }
    ret n
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_guarded_branch_does_not_cover,
  SppCaseBranchMissingElseError, R"(
  fun f(x: Opt[S32]) -> S32 {
    let n = case x of {
      is Some[S32](val) and val > 0 { val }
      is None() { 0 }
    }
    ret n
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_bool_literals_cover_a_bool, R"(
  fun f(b: Bool) -> S32 {
    let n = case b of {
      == true { 1 }
      == false { 0 }
    }
    ret n
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_exhaustive_case_whose_branches_all_return_ends_the_function, R"(
  fun f(x: Opt[S32]) -> S32 {
    case x of {
      is Some[S32](val) { ret val }
      is None() { ret 0 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_else_after_every_member_is_matched,
  SppCaseBranchUnreachableError, R"(
  fun f(x: Opt[S32]) -> S32 {
    ret case x of {
      is Some[S32](val) { val }
      is None() { 0 }
      else { 1 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_branch_repeating_an_earlier_one,
  SppCaseBranchUnreachableError, R"(
  fun f(x: S32) -> Void {
    case x of {
      is S32(..) { }
      is S32(..) { }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_else_after_both_bool_literals,
  SppCaseBranchUnreachableError, R"(
  fun f(b: Bool) -> S32 {
    ret case b of {
      == true { 1 }
      == false { 0 }
      else { 2 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_tuple_of_variants_covered_by_every_corner, R"(
  fun f(x: (Opt[S32], Opt[S32])) -> S32 {
    ret case x of {
      is (Some[S32](val as a), Some[S32](val as b)) { a + b }
      is (Some[S32](val), None()) { val }
      is (None(), Some[S32](val)) { val }
      is (None(), None()) { 0 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_tuple_of_variants_missing_a_corner,
  SppCaseBranchMissingElseError, R"(
  fun f(x: (Opt[S32], Opt[S32])) -> S32 {
    ret case x of {
      is (Some[S32](val as a), Some[S32](val as b)) { a + b }
      is (Some[S32](val), None()) { val }
      is (None(), None()) { 0 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_tuple_corner_already_matched,
  SppCaseBranchUnreachableError, R"(
  fun f(x: (Opt[S32], Opt[S32])) -> S32 {
    ret case x of {
      is (Some[S32](val), None()) { val }
      is (None(), _) { 0 }
      is (None(), None()) { 0 }
      else { 1 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_nested_variant_covered_through_its_field, R"(
  fun f(x: Opt[Opt[S32]]) -> S32 {
    ret case x of {
      is Some[Opt[S32]](val=Some[S32](val)) { val }
      is Some[Opt[S32]](val=None()) { 0 }
      is None() { 0 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_nested_variant_covered_by_refining_types, R"(
  fun f(x: Opt[Opt[S32]]) -> S32 {
    ret case x of {
      is Some[Some[S32]](val) { val.val }
      is Some[None](..) { 0 }
      is None() { 0 }
    }
  }
)");

// A refined type and a binding on the same field. "Some[Some[S32]]" refines "val" to "Some(_)", and the binding
// "val=Some[S32](val)" says "Some(_)" again; "Meet" meets the two constructor patterns field by field (N1.8).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_nested_variant_covered_by_refining_type_and_binding, R"(
  fun f(x: Opt[Opt[S32]]) -> S32 {
    ret case x of {
      is Some[Some[S32]](val=Some[S32](val)) { val }
      is Some[None](..) { 0 }
      is None() { 0 }
    }
  }
)");

// The same, a level deeper: the binding refines the refined field again.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_doubly_nested_variant_covered_by_refining_type_and_binding, R"(
  fun f(x: Opt[Opt[Opt[S32]]]) -> S32 {
    ret case x of {
      is Some[Some[Opt[S32]]](val=Some[Opt[S32]](val=Some[S32](val))) { val }
      is Some[Some[Opt[S32]]](val=Some[Opt[S32]](val=None())) { 1 }
      is Some[None](..) { 2 }
      is None() { 3 }
    }
  }
)");

// Once the refined pattern covers its member, an "else" after the rest is unreachable.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_else_after_nested_variant_covered_by_refining_type_and_binding,
  SppCaseBranchUnreachableError, R"(
  fun f(x: Opt[Opt[S32]]) -> S32 {
    ret case x of {
      is Some[Some[S32]](val=Some[S32](val)) { val }
      is Some[None](..) { 0 }
      is None() { 0 }
      else { 1 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_refining_type_leaves_its_member_open,
  SppCaseBranchMissingElseError, R"(
  fun f(x: Opt[Opt[S32]]) -> S32 {
    ret case x of {
      is Some[Some[S32]](val) { val.val }
      is None() { 0 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_tuple_of_bools_covered_by_literals, R"(
  fun f(x: (Bool, Bool)) -> S32 {
    ret case x of {
      is (true, true) { 0 }
      is (true, false) { 1 }
      is (false, _) { 2 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_integer_literals_never_cover,
  SppCaseBranchMissingElseError, R"(
  fun f(x: (S32, Bool)) -> S32 {
    ret case x of {
      is (0, true) { 0 }
      is (0, false) { 1 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_integer_literal,
  SppCaseBranchUnreachableError, R"(
  fun f(x: (S32, Bool)) -> S32 {
    ret case x of {
      is (0, _) { 0 }
      is (0, true) { 1 }
      else { 2 }
    }
  }
)");

// A literal is keyed by its value, not its spelling: "16" and "0x10" are one value, and so are "5" and "5_s32" in an
// "S32" column (every literal in one column has the column's type).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_integer_literal_spelled_in_hex,
  SppCaseBranchUnreachableError, R"(
  fun f(x: (S32, Bool)) -> S32 {
    ret case x of {
      is (16, _) { 0 }
      is (0x10, true) { 1 }
      else { 2 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_integer_literal_with_and_without_suffix,
  SppCaseBranchUnreachableError, R"(
  fun f(x: (S32, Bool)) -> S32 {
    ret case x of {
      is (5, _) { 0 }
      is (5_s32, true) { 1 }
      else { 2 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_attribute_literal_spelled_differently,
  SppCaseBranchUnreachableError, R"(
  cls LitPoint {
    !public x: S32
    !public y: S32
  }

  sup LitPoint ext std::copy::Copy { }

  fun f(p: LitPoint) -> S32 {
    ret case p of {
      is LitPoint(x=0, ..) { 0 }
      is LitPoint(x=0x0, ..) { 1 }
      else { 2 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_distinct_integer_literals, R"(
  fun f(x: (S32, Bool)) -> S32 {
    ret case x of {
      is (5, _) { 0 }
      is (6, _) { 1 }
      is (0x7, _) { 2 }
      else { 3 }
    }
  }
)");

// A comparing branch's literal is the value it names, as a destructure's literal is: a repeated "== 1" is unreachable,
// as "is (1, _)" repeated is (N1.9).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_equality_literal,
  SppCaseBranchUnreachableError, R"(
  fun f(x: S32) -> S32 {
    ret case x of {
      == 1 { 1 }
      == 1 { 2 }
      else { 3 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_equality_literal_spelled_in_hex,
  SppCaseBranchUnreachableError, R"(
  fun f(x: S32) -> S32 {
    ret case x of {
      == 16 { 1 }
      == 0x10 { 2 }
      else { 3 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_distinct_equality_literals, R"(
  fun f(x: S32) -> S32 {
    ret case x of {
      == 1 { 1 }
      == 2 { 2 }
      else { 3 }
    }
  }
)");

// Comparing with anything but a literal tests something coverage cannot read, so it is never shadowed by one.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_equality_with_a_variable_after_a_literal, R"(
  fun f(x: S32, y: S32) -> S32 {
    ret case x of {
      == 1 { 1 }
      == y { 2 }
      else { 3 }
    }
  }
)");

// The variant behind an alias is found however long the chain to it ("ColumnOf" follows it with no hop limit).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_exhaustive_case_through_a_long_alias_chain, R"(
  type A0[T] = std::option::Opt[T]
  type A1[T] = A0[T]
  type A2[T] = A1[T]
  type A3[T] = A2[T]
  type A4[T] = A3[T]
  type A5[T] = A4[T]
  type A6[T] = A5[T]
  type A7[T] = A6[T]
  type A8[T] = A7[T]

  fun f(o: A8[S32]) -> S32 {
    case o of {
      is std::option::Some[S32](val) { ret val }
      is std::option::None() { ret 0_s32 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_float_value_branch_unreachable,
  SppCaseBranchUnreachableError, R"(
  fun f(x: F64) -> S32 {
    case x of {
      == 1.5_f64 { ret 1 }
      == 1.50_f64 { ret 2 }
      else { ret 3 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_string_value_branch_unreachable,
  SppCaseBranchUnreachableError, R"(
  fun f(s: &StrView) -> S32 {
    case s of {
      == "a" { ret 1 }
      == "a" { ret 2 }
      else { ret 3 }
    }
  }
)");

// A literal arm is its value, however it is escaped: "\x41" repeats "A", as '\x41' repeats 'A'.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_escaped_string_value_branch_unreachable,
  SppCaseBranchUnreachableError, R"(
  fun f(s: &StrView) -> S32 {
    case s of {
      == "A" { ret 1 }
      == "\x41" { ret 2 }
      else { ret 3 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_different_escaped_string_value_branches, R"(
  fun f(s: &StrView) -> S32 {
    case s of {
      == "A" { ret 1 }
      == "\x42" { ret 2 }
      else { ret 3 }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_repeated_escaped_char_value_branch_unreachable,
  SppCaseBranchUnreachableError, R"(
  fun f(c: Char) -> S32 {
    case c of {
      == 'A' { ret 1 }
      == '\x41' { ret 2 }
      else { ret 3 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_different_escaped_char_value_branches, R"(
  fun f(c: Char) -> S32 {
    case c of {
      == 'A' { ret 1 }
      == '\x42' { ret 2 }
      else { ret 3 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_branches_take_the_widest_variant_type, R"(
  fun f(b: Bool, narrow: S32 or Bool, wide: S32 or Bool or U64) -> Void {
    let mut x = case b { narrow } else { wide }
    x = 1_u64
  }
)");

// A "case" giving a value inside a larger expression takes its own type, not the type the whole expression is assigned
// to (open-bugs #61).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_expression_as_a_comparison_operand, R"(
  fun f(c: Bool) -> Void {
    let a: Bool = (case c { 1_u8 } else { 2_u8 }) == 1_u8
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_expression_as_a_returned_comparison_operand, R"(
  fun f(c: Bool) -> Bool {
    ret (case c { 1_u8 } else { 2_u8 }) == 1_u8
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_expression_as_a_method_receiver, R"(
  fun f(c: Bool) -> U32 {
    ret (case c { 1_u8 } else { 2_u8 }).leading_zeros()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_expression_as_an_object_initializer_argument, R"(
  cls Point { !public x: U8 }

  fun f(c: Bool) -> Point {
    ret Point(x=case c { 1_u8 } else { 2_u8 })
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_expression_as_a_function_argument, R"(
  fun g(x: U8) -> Bool { ret true }

  fun f(c: Bool) -> Bool {
    ret g(case c { 1_u8 } else { 2_u8 })
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_case_expression_widened_by_a_variant_target, R"(
  fun f(c: Bool) -> Opt[S32] {
    ret case c { Some(val=1_s32) } else { None }
  }
)");

// A guard moving part of a binding takes a part of the subject, as moving the whole binding would.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_move_of_part_of_a_binding_in_pattern_guard,
  SppPatternGuardMovesValueError, R"(
  cls GuardInner { !public s: Str }

  fun take(s: Str) -> Bool { ret false }

  fun f(o: Opt[GuardInner]) -> Void {
    case o of {
      is Some(val as v) and take(v.s) { }
      else { }
    }
  }
)");

// A pattern moving a part out of a type with its own "drop" ("is P(a, ..)") takes the subject apart, as "let P(a, ..)
// = p" does: the rest is dropped part by part and "drop" does not run (it was E106 at the subject's scope end). One
// moving nothing ("is P(..)") only tests it, and "drop" still runs.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_skip_pattern_on_a_type_with_its_own_drop, R"(
  cls Owned { !public n: U64 }
  cls P {
    !public a: Owned
    !public b: Owned
  }
  sup P ext std::ops::drop::Drop {
    fun drop(self) -> Void { let P(..) = self }
  }

  fun f() -> Void {
    let p = P(a=Owned(n=1_u64), b=Owned(n=2_u64))
    case p of {
      is P(a, ..) { }
    }
    let q = P(a=Owned(n=1_u64), b=Owned(n=2_u64))
    case q of {
      is P(..) { }
    }
  }
)");

// A compared pattern ("== y") borrows its operand, as any comparison does ("Eq::eq(&self, that: &Rhs)"): the operand
// is still there after the "case", on every path. It was taken as moved on the branch's path (E8 on a later use),
// while the code only borrowed it, so it leaked there.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_compared_operand_is_borrowed, R"(
  fun f() -> Void {
    let s = Str::from("a")
    let y = Str::from("a")
    case s of {
      == y { }
      != y { }
      else { }
    }
    let z = y
  }
)");

// The operand is read where it is compared: one moved before the "case" is still an error.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_compared_operand_moved_before,
  SppUninitializedMemoryUseError, R"(
  fun eat(x: Str) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    let y = Str::from("a")
    eat(y)
    case s of {
      == y { }
      else { }
    }
  }
)");

// Whether a "case" is used is known where it is analysed (N14.15): a used one that can fall through needs an "else",
// however deep it is, and a discarded one's branches need not agree.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_nested_used_case_missing_else,
  SppCaseBranchMissingElseError, R"(
  fun f(a: Bool, b: Bool) -> Void {
    let x = case a { case b { 1 } } else { 2 }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_operand_case_missing_else,
  SppCaseBranchMissingElseError, R"(
  fun f(a: Bool) -> Void {
    let x = 1 + case a { 2 }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_discarded_case_branches_disagree, R"(
  fun f(a: Bool) -> Void {
    case a { 1 } else { "s" }
    { case a { "s" } else { 2 } }
    case a { case a { 1 } } else { "s" }
  }
)");

// As a loop's, a "case"'s missing "else" matters only if its branches give a value: one of statements is "Void"
// whichever way it goes, wherever it stands.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CaseExpressionAst,
  test_valid_void_case_without_else_as_a_final_statement, R"(
  fun run[F: FunRef[(Bool,), Void]](f: F) -> Void { f(true) }

  fun f(a: Bool) -> Void {
    let mut b = a
    run(|c: Bool| { case c { let y = 1 } })
    loop b { b = false } else { case a { let y = 1 } }
    loop b {
      b = false
      exit
    } else { case a { let y = 1 } }
    case a { case b { let y = 1 } } else { let z = 2 }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_closure_value_case_missing_else,
  SppCaseBranchMissingElseError, R"(
  fun f() -> Void {
    let g = |a: Bool| { case a { 1 } }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CaseExpressionAst,
  test_invalid_returning_case_without_else_has_no_value,
  SppTypeMismatchError, R"(
  fun f(a: Bool) -> S32 {
    let x: S32 = case a { ret 1 }
    ret x
  }
)");
