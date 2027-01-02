#include "test_macros.hpp"

// A functor (a class extending a "Fun*" type) is a type of its own, which meets a "Fun*" constraint. It is not a "Fun*"
// value, which a closure calling it is. What calling one does is in "tests/codegen/check-functors.sh".

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFunctorValues,
  test_valid_a_functor_through_a_constraint, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut c = Counts(k=1_s32)
    lent(&a)
    lent(&a)
    lent_mut(&mut c)
    owned(Adds(k=1_s32))
    once(c)
    once(Gives(k=1_s32))
    once(a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestFunctorValues,
  test_valid_a_functor_in_a_closure_as_a_function_value, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    let g = Gives(k=1_s32)
    as_ref(|x: S32 caps &a| -> S32 { ret a(x) })
    as_mov(|x: S32 caps g| -> S32 { ret g(x) })
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    v.append(|x: S32 caps &a| -> S32 { ret a(x) })
    (v[0_uz])(1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_borrowed_functor_as_a_fun_ref,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    as_ref(&a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_borrowed_functor_as_a_wider_function_value,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    as_mov(&a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_mutably_borrowed_functor_as_a_fun_mut,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let mut c = Counts(k=1_s32)
    as_mut(&mut c)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_moved_into_a_fun_ref,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    as_ref(Adds(k=1_s32))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_moved_into_a_fun_mov,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    as_mov(Gives(k=1_s32))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_as_an_inferred_function_value,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    infers(Adds(k=1_s32), 1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_borrowed_functor_as_an_inferred_function_value,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    infers(&a, 1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_in_a_list_of_function_values,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    v.append(&a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_borrowed_functor_through_a_by_value_constraint,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    once(&a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_let_as_a_function_value,
  SppTypeMismatchError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let g: FunMov[(S32,), S32] = Gives(k=1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_returned_as_a_function_value,
  SppTypeMismatchError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun made() -> FunMov[(S32,), S32] { ret Gives(k=1_s32) }
  fun f() -> Void {
    made()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_in_a_tuple_of_function_values,
  SppTypeMismatchError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let g: (FunMov[(S32,), S32], S32) = (Gives(k=1_s32), 1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_in_an_array_of_function_values,
  SppTypeMismatchError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let g: [FunMov[(S32,), S32]; 1_uz] = [Gives(k=1_s32)]
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_as_an_attribute_of_a_function_type,
  SppTypeMismatchError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  cls Holder { !public f: FunMov[(S32,), S32] }
  fun f() -> Void {
    let h = Holder(f=Gives(k=1_s32))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_as_a_variant_holding_a_function_value,
  SppTypeMismatchError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let g: Opt[FunMov[(S32,), S32]] = Some(val=Gives(k=1_s32))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_a_functor_as_a_constant_function_value,
  SppTypeMismatchError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  cmp g: FunRef[(S32,), S32] = Adds(k=1_s32)
  fun f() -> Void {
    as_ref(g)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_using_a_functor_moved_through_a_constraint,
  SppUninitializedMemoryUseError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let g = Gives(k=1_s32)
    once(g)
    once(g)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestFunctorValues,
  test_invalid_moving_a_functor_a_closure_in_a_list_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls Adds { !public k: S32 }
  sup Adds ext FunRef[(S32,), S32] { fun call_ref(&self, x: S32) -> S32 { ret x + self.k } }
  cls Counts { !public k: S32 }
  sup Counts ext FunMut[(S32,), S32] { fun call_mut(&mut self, x: S32) -> S32 { ret x + self.k } }
  cls Gives { !public k: S32 }
  sup Gives ext FunMov[(S32,), S32] { fun call_mov(self, x: S32) -> S32 { ret x + self.k } }

  fun as_ref(f: FunRef[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mut(mut f: FunMut[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun as_mov(f: FunMov[(S32,), S32]) -> S32 { ret f(1_s32) }
  fun infers[T, U](f: FunMov[(T,), U], x: T) -> U { ret f(x) }
  fun lent[F: FunRef[(S32,), S32]](f: &F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun lent_mut[F: FunMut[(S32,), S32]](f: &mut F) -> S32 { ret f(1_s32) }
  fun owned[F: FunRef[(S32,), S32]](f: F) -> S32 { ret f(1_s32) + f(2_s32) }
  fun once[F: FunMov[(S32,), S32]](f: F) -> S32 { ret f(1_s32) }

  fun f() -> Void {
    let a = Adds(k=1_s32)
    let mut v = Vec[FunRef[(S32,), S32]]::new()
    v.append(|x: S32 caps &a| -> S32 { ret a(x) })
    once(a)
    (v[0_uz])(1_s32)
  }
)");
