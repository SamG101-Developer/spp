#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_object_destructure, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  sup Point ext Copy { }

  fun f() -> Void {
    let p = Point(x=1, y=2)
    case p is Point(x, y) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_tuple_destructure, R"(
  fun f() -> Void {
    let t = (1, 2)
    case t is (a, b) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_array_destructure, R"(
  fun f() -> Void {
    let a = [1, 2, 3]
    case a is [x, y, z] { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_nested_variant_pattern, R"(
  fun f() -> Void {
    let o: std::option::Opt[std::option::Opt[S32]] =
      std::option::Some(val=std::option::Some(val=1))
    case o is std::option::Some[std::option::Some[S32]](val) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_subject_is_a_call_rather_than_a_name, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun make() -> Point {
    ret Point(x=1, y=2)
  }

  fun f() -> Void {
    case make() is Point(x, y) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_subject_reached_through_a_field, R"(
  cls Inner {
    !public a: S32
    !public b: S32
  }
  cls Outer { !public inner: Inner }

  sup Inner ext Copy { }
  sup Outer ext Copy { }

  fun f() -> Void {
    let o = Outer(inner=Inner(a=1, b=2))
    case o.inner is Inner(a, b) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_skip_the_remaining_attributes, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  sup Point ext Copy { }

  fun f() -> Void {
    let p = Point(x=1, y=2)
    case p is Point(x, ..) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_borrowed_subject, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun g(p: &Point) -> Void {
    case p is Point(&x, ..) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_several_branches_over_one_subject, R"(
  fun f() -> Void {
    let o: std::option::Opt[S32] = std::option::Some(val=1)
    case o of {
      is std::option::Some[S32](val) { }
      is std::option::None() { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_bare_alternative_of_a_variant, R"(
  fun f() -> Void {
    let v: S32 or Bool = 1
    case v of {
      is S32() { }
      is Bool() { }
    }
  }
)");

// A subject that is no place is analysed once. A destructuring pattern read it
// through a clone of the analysed expression: a resolved call's clone skips
// analysis, so a closure argument opened no scopes there, and the clone's
// memory check walked into the wrong one (open-bugs #62, a segfault); a moved
// argument was moved twice (E5).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_closure_call_subject_variant_destructure, R"(
  fun f() -> Void {
    case "abc".find_if(|c: Char| c == 'b') is Some[USize](val) {
      let x = val
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_closure_call_subject_object_destructure, R"(
  cls P { !public a: Bool }

  fun mk(f: FunRef[(S32,), Bool]) -> P { ret P(a=f(1_s32)) }

  fun f() -> Void {
    case mk(|x: S32| x == 1_s32) is P(a) { }
  }
)");

// A deref is read as a name only when its operand is one. A deref of a call was not hoisted, so its clone was analysed
// again, as above (open-bugs #62, a segfault). The call is hoisted, and the deref kept over its name.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_closure_call_subject_deref_object_destructure, R"(
  cls P { !public a: Bool }
  sup P ext std::copy::Copy { }

  cls H { !public p: P }

  sup H {
    !public cor find(&self, f: FunRef[(S32,), Bool]) -> std::generator::GenOnce[&P] {
      gen &self.p
    }
  }

  fun f() -> Void {
    let h = H(p=P(a=true))
    case h.find(|x: S32| x == 1_s32)@ of {
      is P(a) { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_closure_call_subject_destructure_binding_nothing, R"(
  fun f() -> Void {
    case "abc".find_if(|c: Char| c == 'b') of {
      is Some[USize](..) { }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestCaseSubjectEvaluation,
  test_valid_call_moving_its_argument_as_destructured_subject, R"(
  cls K { !public v: S32 }

  fun wrap(k: K) -> Opt[K] { ret Some[K](val=k) }

  fun f() -> Void {
    let k = K(v=1_s32)
    case wrap(k) of {
      is Some[K](val) { }
      else { }
    }
  }
)");

// A hoisted subject is read through a name made for it ("$case.<uid>"), which underlined its own spelling's length
// from the subject's start, past the code as written.
SPP_TEST_SHOULD_FAIL_SEMANTIC_CONTEXT_AT(
  TestCaseSubjectEvaluation,
  test_invalid_hoisted_subject_underlines_the_subject_as_written,
  SppTypeMismatchError, "mk()", R"(
  cls Q { !public a: Bool }
  cls R { !public a: Bool }

  fun mk() -> R or Bool { ret true }

  fun f() -> Void {
    case mk() of {
      is Q(a) { }
    }
  }
)");
