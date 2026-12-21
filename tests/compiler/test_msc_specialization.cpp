#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_specialization_vector_string, R"(
  sup Vec[Str] {
    !public
    fun test_func(&self) -> S32 {
      ret 1
    }
  }

  sup S32 {
    !public
    fun to_string(&self) -> Str {
      ret Str::from("")
    }
  }

  fun f() -> Void {
    let mut v = Vec[Str]()
    let mut x = v.test_func()
    x = 1234
    v.append(x.to_string())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSpecialization,
  test_specialization_failure_different_generic,
  SppIdentifierUnknownError, R"(
  sup Vec[Str] {
    !public
    fun test_func(&self) -> S32 {
      ret 1
    }
  }

  fun f() -> Void {
    let v = Vec[Bool]()
    let x = v.test_func()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_methods_on_different_generic_names, R"(
  cls MyType[T] {
    !public
    a: T
  }

  sup [T] MyType[T] {
    !public
    fun test_func_0(self) -> T {
      let MyType[T](a) = self
      ret a
    }
  }

  sup [U] MyType[U] {
    !public
    fun test_func_1(self) -> U {
      let MyType[U](a) = self
      ret a
    }
  }

  sup S32 {
    !public
    fun to_string(&self) -> Str {
      ret Str::from("")
    }
  }

  fun f() -> Void {
    let t = MyType[S32]()
    let a = t.test_func_0()

    let u = MyType[Str]()
    let mut b = u.test_func_1()

    std::mem::ops::drop(b)
    b = a.to_string()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_blanket_specialization, R"(
  sup [T] T {
    !public
    fun test_func(&self) -> S32 {
      ret 1
    }
  }

  fun f() -> Void {
    let x = 1.test_func()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_constraint_specialization_valid, R"(
  cls MyType[T] { }
  sup [T: Copy] MyType[T] {
    !public
    fun copy_only(&self) -> S32 { ret 1 }
  }

  fun f() -> Void {
    let x = MyType[U32]()
    let mut y = x.copy_only()
    y = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSpecialization,
  test_constraint_specialization_invalid,
  SppIdentifierUnknownError, R"(
  cls MyType[T] { }
  sup [T: Copy] MyType[T] {
    !public
    fun copy_only(&self) -> S32 { ret 1 }
  }

  fun f() -> Void {
    let x = MyType[Str]()
    let y = x.copy_only()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_partial_specialization_valid, R"(
  cls Pair[A, B] { }
  sup [A] Pair[A, S32] {
    !public
    fun second_is_s32(&self) -> S32 { ret 1 }
  }

  fun f() -> Void {
    let x = Pair[Bool, S32]()
    let mut y = x.second_is_s32()
    y = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestSpecialization,
  test_partial_specialization_invalid,
  SppIdentifierUnknownError, R"(
  cls Pair[A, B] { }
  sup [A] Pair[A, S32] {
    !public
    fun second_is_s32(&self) -> S32 { ret 1 }
  }

  fun f() -> Void {
    let x = Pair[Bool, Bool]()
    let y = x.second_is_s32()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_narrower_twin_keeps_super_class_for_nested_use, R"(
  cls Ser { }
  sup Ser {
    !public !abstract_method
    fun save(obj: &Self) -> S32 { }
  }
  cls Wire { }
  cls Num { }
  sup Num ext Wire { }
  cls Box[T] { }
  sup [T: Wire] T ext Ser { fun save(obj: &Self) -> S32 { ret 1 } }
  sup [T: Ser] Box[T] ext Ser { fun save(obj: &Self) -> S32 { ret 2 } }
  sup [T: Wire and Ser] Box[T] ext Ser { fun save(obj: &Self) -> S32 { ret 3 } }

  fun f() -> Void {
    let mut a = Box[Num]::save(&Box[Num]())
    a = Box[Box[Num]]::save(&Box[Box[Num]]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_narrower_twin_keeps_super_class_for_constraint, R"(
  cls Ser { }
  cls Wire { }
  cls Num { }
  sup Num ext Wire { }
  cls Box[T] { }
  sup [T: Wire] T ext Ser { }
  sup [T: Ser] Box[T] ext Ser { }
  sup [T: Wire and Ser] Box[T] ext Ser { }

  fun g[T: Ser](x: &T) -> Void { }

  fun f() -> Void {
    g(&Box[Num]())
  }
)");

// A constraint naming another of its block's parameters is read with that parameter bound: "sup [T: Tag[Q]] X[T, Q]"
// is within "sup [T: Tag[U], U] X[T, U]", as "U" is "Q" there. Read unbound, neither was within the other (E52).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_narrower_block_through_a_constraint_naming_a_later_parameter, R"(
  cls Tag[X] { }
  cls Q { }
  cls P { }
  sup P ext Tag[Q] { }
  cls X[T, U] { }
  sup [T: Tag[U], U] X[T, U] { !public fun f(&self) -> Bool { ret true } }
  sup [T: Tag[Q]] X[T, Q] { !public fun f(&self) -> S32 { ret 2_s32 } }

  fun g() -> Void {
    let x: S32 = X[P, Q]().f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestSpecialization,
  test_narrower_block_through_a_constraint_naming_an_earlier_parameter, R"(
  cls Tag[X] { }
  cls Q { }
  cls P { }
  sup P ext Tag[Q] { }
  cls Y[U, T] { }
  sup [U, T: Tag[U]] Y[U, T] { !public fun f(&self) -> Bool { ret true } }
  sup [T: Tag[Q]] Y[Q, T] { !public fun f(&self) -> S32 { ret 2_s32 } }

  fun g() -> Void {
    let x: S32 = Y[Q, P]().f()
  }
)");
