#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_memory_copy, R"(
  fun f() -> Void {
    let x = 123_uz
    let a = x
    let b = x
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_memory_copy_custom_type, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  sup Point ext Copy { }

  fun f() -> Void {
    let p = Point(x=5, y=5)
    let a = p
    let b = p
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_memory_copy_custom_generic_type, R"(
  cls Point[T] {
    !public x: T
    !public y: T
  }

  sup [T] Point[T] ext Copy { }

  fun f() -> Void {
    let p = Point(x=5, y=5)
    let a = p
    let b = p
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_memory_copy_by_constrained_generic, R"(
  fun g[T: Copy](t: T) -> T {
    let x = t
    ret t
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_memory_copy_by_constrained_generic_layered, R"(
  cls CopyableType { }
  sup CopyableType ext Copy { }

  fun g[T: CopyableType and Copy](t: T) -> T {
    let x = t
    ret t
  }
)");

// Negative counterparts: without an opt-in Copy, a value is moved by default and cannot be reused.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_memory_non_copyable_struct_used_twice,
  SppUninitializedMemoryUseError, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let p = Point(x=5, y=5)
    let a = p
    let b = p
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_memory_non_copyable_generic_moved_twice,
  SppUninitializedMemoryUseError, R"(
  fun g[T](t: T) -> T {
    let x = t
    ret t
  }
)");

// A copyable attribute can be read repeatedly out of a non-copyable struct (partial copy).
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_memory_copy_copyable_attribute_from_non_copyable_struct, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let p = Point(x=5, y=5)
    let a = p.x
    let b = p.x
  }
)");

// "Copy" is accepted over a type whose attributes are not all copyable, so the owned attribute is duplicated and
// ends up consumed twice. A concrete class is refused; an instance of a generic one ("P[Str]" under
// "sup [T] P[T] ext Copy") is simply not "Copy", so it is moved rather than copied.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_over_a_type_holding_a_str,
  SppGenericConstraintError, R"(
  cls CopyStrHolder { !public l: Str }

  sup CopyStrHolder ext Copy { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_over_a_type_holding_a_linear_class,
  SppGenericConstraintError, R"(
  cls CopyLinearInner { }
  cls CopyLinearHolder { !public l: CopyLinearInner }

  sup CopyLinearHolder ext Copy { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_generic_instantiated_with_a_str,
  SppUninitializedMemoryUseError, R"(
  cls CopyGenHolder[T] { !public x: T }

  sup [T] CopyGenHolder[T] ext Copy { }

  fun g() -> Void {
    let p = CopyGenHolder[Str](x=Str::from("x"))
    let a = p
    let b = p
    let CopyGenHolder[Str](x) = a
    let CopyGenHolder[Str](x as y) = b
    std::mem::ops::drop(x)
    std::mem::ops::drop(y)
  }
)");

// A borrow, shared or not, is used up where it is passed or bound by name: "&a" / "&mut a" lends it instead. Whether
// what it borrows is "Copy" does not matter.

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_variant_of_a_shared_borrow,
  SppUninitializedMemoryUseError, R"(
  cls CopyBorrowed { !public x: S32 }

  fun f(c: &CopyBorrowed) -> Void {
    let r: &CopyBorrowed or None = c
    let a = r
    let b = r
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_shared_borrow_passed_twice,
  SppUninitializedMemoryUseError, R"(
  fun read(s: &S32) -> Void { }

  fun f(s: &S32) -> Void {
    read(s)
    read(s)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_shared_borrow_lent_then_passed, R"(
  fun read(s: &Str) -> Void { }

  fun f(s: &Str) -> Void {
    read(&s)
    read(s)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_mut_borrow_of_a_copy_type_bound_twice,
  SppUninitializedMemoryUseError, R"(
  fun f(n: &mut S32) -> Void {
    let a = n
    let b = n
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_mut_borrow_lent_then_passed, R"(
  fun bump(n: &mut S32) -> Void { n@ += 1 }

  fun f(n: &mut S32) -> Void {
    bump(&mut n)
    bump(n)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_borrow_never_meets_copy,
  SppFunctionCallNoValidSignaturesError, R"(
  fun needs_copy[T: Copy]() -> Void { }

  fun f() -> Void {
    needs_copy[&S32 or None]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_variant_of_a_mut_borrow,
  SppUninitializedMemoryUseError, R"(
  cls CopyBorrowedMut { !public x: S32 }

  fun f(c: &mut CopyBorrowedMut) -> Void {
    let r: &mut CopyBorrowedMut or None = c
    let a = r
    let b = r
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_is_not_taken_from_a_super_class,
  SppUninitializedMemoryUseError, R"(
  cls Base { !public a: S32 }
  sup Base ext Copy { }
  cls Derived { !public b: S32 }
  sup Derived ext Base { }

  fun f(d: Derived) -> Void {
    let a = d
    let b = d
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_copy_written_again_on_the_derived_class, R"(
  cls Base { !public a: S32 }
  sup Base ext Copy { }
  cls Derived { !public b: S32 }
  sup Derived ext Base { }
  sup Derived ext Copy { }

  fun f(d: Derived) -> Void {
    let a = d
    let b = d
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_generic_class_does_not_take_copy_from_a_super_class,
  SppUninitializedMemoryUseError, R"(
  cls Base { !public a: S32 }
  sup Base ext Copy { }
  cls Derived[T] { !public b: T }
  sup [T] Derived[T] ext Base { }

  fun f(d: Derived[S32]) -> Void {
    let a = d
    let b = d
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_constraint_met_through_a_super_class,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Base { !public a: S32 }
  sup Base ext Copy { }
  cls Derived { !public b: S32 }
  sup Derived ext Base { }

  fun needs_copy[T: Copy]() -> Void { }
  fun f() -> Void { needs_copy[Derived]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_parameter_constrained_by_a_copy_class_moves,
  SppUninitializedMemoryUseError, R"(
  cls Base { }
  sup Base ext Copy { }

  fun f[T: Base](v: T) -> Void {
    let a = v
    let b = v
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_drop_on_a_class_over_a_copy_class, R"(
  cls Base { !public a: S32 }
  sup Base ext Copy { }
  cls Derived { !public b: S32 }
  sup Derived ext Base { }
  sup Derived ext std::ops::drop::Drop { fun drop(self) -> Void { } }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_copy_read_by_a_value_in_a_signature, R"(
  cls Sized[cmp n: S32] { }

  fun f(s: Sized[count()]) -> Void { }

  cmp fun count() -> S32 {
    let a = [Point(x=4_s32); 2_uz]
    ret 4_s32
  }

  cls Point { !public x: S32 }
  sup Point ext Copy { }

  fun g() -> Void { f(Sized[4_s32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_callback_passed_on_twice,
  SppUninitializedMemoryUseError, R"(
  fun once[F: FunRef[(S32,), S32]](f: F, x: S32) -> S32 { ret f(x) }
  fun inc(x: S32) -> S32 { ret x + 1_s32 }

  fun twice[F: FunRef[(S32,), S32]](f: F, x: S32) -> S32 {
    let a = once(f, x)
    ret once(f, a)
  }

  fun g() -> S32 { ret twice(inc, 1_s32) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_copy_callback_passed_on_twice, R"(
  fun once[F: FunRef[(S32,), S32]](f: F, x: S32) -> S32 { ret f(x) }
  fun inc(x: S32) -> S32 { ret x + 1_s32 }

  fun twice[F: FunRef[(S32,), S32] and Copy](f: F, x: S32) -> S32 {
    let a = once(f, x)
    ret once(f, a)
  }

  fun g() -> S32 {
    let by_name = twice(inc, 1_s32)
    ret twice(|x: S32| x + 2_s32, by_name)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstMemoryCopy,
  test_valid_callback_called_twice_then_passed_on, R"(
  fun once[F: FunRef[(S32,), S32]](f: F, x: S32) -> S32 { ret f(x) }
  fun inc(x: S32) -> S32 { ret x + 1_s32 }

  fun many[F: FunRef[(S32,), S32]](f: F, x: S32) -> S32 {
    let a = f(x)
    let b = f(a)
    ret once(f, b)
  }

  fun g() -> S32 { ret many(inc, 1_s32) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstMemoryCopy,
  test_invalid_copy_callback_given_a_closure_that_owns,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Owned { !public n: S32 }

  fun take[F: FunMov[(S32,), S32] and Copy](f: F) -> Void { }

  fun g() -> Void {
    let o = Owned(n=1_s32)
    take(|x: S32 caps o| x + o.n)
  }
)");
