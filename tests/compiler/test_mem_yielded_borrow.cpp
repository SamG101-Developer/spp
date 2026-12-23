#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_partial_move_from_yielded_borrow_via_variable,
  SppMoveFromBorrowedMemoryError, R"(
  cls A {
    !public a: Str
  }

  cor g() -> Gen[&A] { }

  fun f() -> Void {
    let mut generator = g()
    let a = generator.res()
    let b = case a of {
      is &A(..) { a.a }
      else { Str::from("nothing") }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_partial_move_from_yielded_borrow_directly,
  SppMoveFromBorrowedMemoryError, R"(
  cls A {
    !public a: Str
  }

  cor g() -> Gen[&A] { }

  fun f() -> Void {
    let mut generator = g()
    let b = case generator.res() of {
      is &A(a) { a }
      else { Str::from("nothing") }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_use_mut_borrow_after_conflicting_ref_borrow_created_simple,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &Str) -> Gen[Str] { }

  fun h(a: &mut Str) -> Void { }

  fun f() -> Void {
    let mut x = Str::from("hello world")
    let mut coroutine = g(&x)  # take an immutable borrow
    h(&mut x)                  # conflicting mutable borrow
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_use_ref_borrow_after_conflicting_mut_borrow_created_simple,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &mut Str) -> Gen[Str] { }

  fun h(a: &Str) -> Void { }

  fun f() -> Void {
    let mut x = Str::from("hello world")
    let mut coroutine = g(&mut x)  # take a mutable borrow
    h(&x)                          # conflicting immutable
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_use_mut_borrow_after_conflicting_mut_borrow_created_simple,
  SppMemoryOverlapUsageError, R"(
  cor g(a: &mut Str) -> Gen[Str] { }

  fun h(a: &mut Str) -> Void { }

  fun f() -> Void {
    let mut x = Str::from("hello world")
    let mut coroutine = g(&mut x)  # take a mutable borrow
    h(&mut x)                      # conflicting mutable borrow
    std::hints::black_box(&coroutine)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_use_ref_borrow_after_conflicting_ref_borrow_created_simple, R"(
  cor g(a: &Str) -> Gen[Str] { }

  fun h(a: &Str) -> Void { }

  fun f() -> Void {
    let x = Str::from("hello world")
    {
      let mut coroutine = g(&x)  # take an immutable borrow
      h(&x)                      # conflicting immutable borrow does not invalidate the first immutable borrow
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_define_conflicting_mut_borrow_after_mut_borrow_created,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let generator_mut_1 = object.custom_iter_mut()
    let generator_mut_2 = object.custom_iter_mut()
    std::hints::black_box(&generator_mut_1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_define_conflicting_ref_borrow_after_mut_borrow_created,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let generator_mut = object.custom_iter_mut()
    let generator_ref = object.custom_iter_ref()
    std::hints::black_box(&generator_mut)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_define_conflicting_mut_borrow_after_ref_borrow_created,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let generator_ref = object.custom_iter_ref()
    let generator_mut = object.custom_iter_mut()
    std::hints::black_box(&generator_ref)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_define_conflicting_ref_borrow_after_ref_borrow_created, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    {
      let generator_ref_1 = object.custom_iter_ref()
      let generator_ref_2 = object.custom_iter_ref()
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_create_mut_borrow_create_ref_borrow_use_mut_borrow,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let mut generator_mut = object.custom_iter_mut()
    let generator_ref = object.custom_iter_ref()
    std::hints::black_box(&generator_mut)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_create_ref_borrow_create_mut_borrow_use_ref_borrow,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let generator_ref = object.custom_iter_ref()
    let mut generator_mut = object.custom_iter_mut()
    std::hints::black_box(&generator_ref)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_create_mut_borrow_create_mut_borrow_use_mut_borrow,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let mut generator_mut_1 = object.custom_iter_mut()
    let mut generator_mut_2 = object.custom_iter_mut()
    std::hints::black_box(&generator_mut_1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_create_mut_borrow_create_ref_borrow_use_mut_borrow_with_scoping,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let generator_mut: Gen[&mut Str, Void]
    case true {
      generator_mut = object.custom_iter_mut()
    }
    else {
      generator_mut = object.custom_iter_mut()
    }
    let generator_ref = object.custom_iter_ref()
    std::hints::black_box(&generator_mut)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_create_ref_borrow_create_mut_borrow_use_ref_borrow_with_scoping,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let generator_ref: Gen[&Str, Void]
    case true {
      generator_ref = object.custom_iter_ref()
    }
    else {
      generator_ref = object.custom_iter_ref()
    }
    let mut generator_mut = object.custom_iter_mut()
    std::hints::black_box(&generator_ref)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_create_mut_borrow_create_mut_borrow_use_mut_borrow_with_scoping,
  SppMemoryOverlapUsageError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    let generator_mut_1: Gen[&mut Str, Void]
    case true {
      generator_mut_1 = object.custom_iter_mut()
    }
    else {
      generator_mut_1 = object.custom_iter_mut()
    }
    let mut generator_mut_2 = object.custom_iter_mut()
    std::hints::black_box(&generator_mut_1)
  }
)");

// FIXED (the test itself moved "object" while a generator still borrowed it, or looped forever)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_create_ref_borrow_create_ref_borrow_use_ref_borrow_with_scoping, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let object = MyType()
    {
      let mut generator_ref_1: Gen[&Str, Void]
      case true {
        generator_ref_1 = object.custom_iter_ref()
      }
      else {
        generator_ref_1 = object.custom_iter_ref()
      }
      let generator_ref_2 = object.custom_iter_ref()
      std::mem::ops::drop(generator_ref_1.res())
    }
  }
)");

// Resuming a generator ends every "&mut" borrow it yielded before (the next yield may be the same element).
// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_use_mut_borrow_after_conflicting_mut_borrow_created_for_resume,
  SppUninitializedMemoryUseError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    {
      let mut generator_mut = object.custom_iter_mut()
      let x = generator_mut.res()
      let y = generator_mut.res()
      let z = case x of {
        is &mut Str(..) { x.to_uppercase() }
        else { Str::from("") }
      }
      std::mem::ops::drop(z)
      std::mem::ops::drop(x)
    }
    std::mem::ops::drop(object)
  }
)");

// A "&" yield ends at the next resume, as a "&mut" one does: it may point into the generator's frame, which the resume
// moves on (or finishes).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_use_ref_borrow_after_the_next_resume,
  SppUninitializedMemoryUseError, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    {
      let mut generator_ref = object.custom_iter_ref()
      let x = generator_ref.res()
      let y = generator_ref.res()
      let z = case x of {
        is &Str(..) { x.to_uppercase() }
        else { Str::from("") }
      }
    }
  }
)");

// FIXED (the test itself moved "object" while a generator still borrowed it, or looped forever)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_use_mut_borrow_after_conflicting_ref_borrow_created_with_scoping, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    loop true {
      let generator_mut = object.custom_iter_mut()
      exit
    }
    {
      let mut generator_ref = object.custom_iter_ref()
      std::mem::ops::drop(generator_ref.res())
    }
  }
)");

// FIXED (the test itself moved "object" while a generator still borrowed it, or looped forever)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_use_ref_borrow_after_conflicting_mut_borrow_created_with_scoping, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    loop true {
      let generator_ref = object.custom_iter_ref()
      exit
    }
    {
      let mut generator_mut = object.custom_iter_mut()
      std::mem::ops::drop(generator_mut.res())
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_use_mut_borrow_after_conflicting_mut_borrow_created_with_scoping, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn() -> Void {
    let mut object = MyType()
    loop true {
      let generator_mut_1 = object.custom_iter_mut()
      exit
    }
    {
      let mut generator_mut_1 = object.custom_iter_mut()
      let x = generator_mut_1.res()
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_use_ref_borrow_after_conflicting_ref_borrow_created_with_scoping_2, R"(
  cls MyType { }
  sup MyType {
    !public cor custom_iter_ref(&self) -> Gen[&Str, Void] { }
    !public cor custom_iter_mut(&mut self) -> Gen[&mut Str, Void] { }
  }

  fun test_fn(b: Bool) -> Void {
    let object = MyType()
    loop b {
      let generator_ref_1 = object.custom_iter_ref()
    }
    {
      let mut generator_ref_2 = object.custom_iter_ref()
      std::mem::ops::drop(generator_ref_2.res())
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_partial_move_from_owned_yielded_value, R"(
  cls A {
    !public a: Str
  }

  cor g() -> Gen[A] { }

  fun f() -> Void {
    let mut generator = g()
    let b = case generator.res() of {
      is A(a) { a }
      else { Str::from("nothing") }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_copy_attribute_from_yielded_borrow_directly, R"(
  cls A {
    !public a: U32
  }

  cor g() -> Gen[&A] { }

  fun f() -> Void {
    let mut generator = g()
    let b = case generator.res() of {
      is &A(a) { a }
      else { 0_u32 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_copy_attribute_from_yielded_borrow_via_variable, R"(
  cls A {
    !public a: U32
  }

  cor g() -> Gen[&A] { }

  fun f() -> Void {
    let mut generator = g()
    let a = generator.res()
    let b = case a of {
      is &A(..) { a.a }
      else { 0_u32 }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_assign_narrowed_yielded_borrow_to_outer_binding, R"(
  fun f(b: Bool) -> Void {
    let mut v = Vec[Str]()
    {
      let mut i = v.iter_mut()
      loop b {
        let mut e2: &mut Str
        let e1 = i.res()
        case e1 of {
          is &mut Str(..) { e2 = e1 }
          else { }
        }
      }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_mut_yield_consumed_before_the_next_resume, R"(
  cls MyType { }
  sup MyType { !public cor it(&mut self) -> Gen[&mut Str, Void] { } }

  fun f() -> Void {
    let mut object = MyType()
    {
      let mut g = object.it()
      let x = g.res()
      std::mem::ops::drop(x)
      let y = g.res()
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_mut_yield_rebound_by_the_next_resume, R"(
  cls MyType { }
  sup MyType { !public cor it(&mut self) -> Gen[&mut Str, Void] { } }

  fun f() -> Void {
    let mut object = MyType()
    {
      let mut g = object.it()
      let mut x = g.res()
      x = g.res()
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_fresh_mut_yield_per_iteration, R"(
  cls MyType { }
  sup MyType { !public cor it(&mut self) -> Gen[&mut Str, Void] { } }

  fun f(b: Bool) -> Void {
    let mut object = MyType()
    {
      let mut g = object.it()
      loop b {
        let y = g.res()
      }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_mut_yield_used_after_a_resume_in_an_inner_scope,
  SppUninitializedMemoryUseError, R"(
  cls MyType { }
  sup MyType { !public cor it(&mut self) -> Gen[&mut Str, Void] { } }

  fun f() -> Void {
    let mut object = MyType()
    {
      let mut g = object.it()
      let x = g.res()
      {
        let y = g.res()
        std::mem::ops::drop(y)
      }
      std::mem::ops::drop(x)
    }
    std::mem::ops::drop(object)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_mut_yield_used_after_a_resume_in_one_branch,
  SppInconsistentlyInitializedMemoryUseError, R"(
  cls MyType { }
  sup MyType { !public cor it(&mut self) -> Gen[&mut Str, Void] { } }

  fun f(b: Bool) -> Void {
    let mut object = MyType()
    {
      let mut g = object.it()
      let x = g.res()
      case b {
        let y = g.res()
        std::mem::ops::drop(y)
      }
      std::mem::ops::drop(x)
    }
    std::mem::ops::drop(object)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_mut_yield_used_after_a_resume_in_a_loop,
  SppInconsistentlyInitializedMemoryUseError, R"(
  cls MyType { }
  sup MyType { !public cor it(&mut self) -> Gen[&mut Str, Void] { } }

  fun f(b: Bool) -> Void {
    let mut object = MyType()
    {
      let mut g = object.it()
      let x = g.res()
      loop b {
        let y = g.res()
        std::mem::ops::drop(y)
      }
      std::mem::ops::drop(x)
    }
    std::mem::ops::drop(object)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_use_ref_borrow_of_the_frame_after_the_generator_is_dropped,
  SppMovingEscapingBorrowedMemoryError, R"(
  cor g() -> Gen[&Str] {
    let a = Str::from("frame local")
    gen &a
  }

  fun f() -> Void {
    let mut it = g()
    let x = it.res()
    std::mem::ops::drop(it)
    case x of {
      is &Str(..) { let n = x.to_uppercase() }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_use_ref_borrow_of_the_frame_before_the_next_resume, R"(
  cor g() -> Gen[&Str] {
    let a = Str::from("frame local")
    gen &a
  }

  fun f() -> Void {
    let mut it = g()
    let x = it.res()
    case x of {
      is &Str(..) { let n = x.to_uppercase() }
      else { }
    }
    let y = it.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_move_owner_of_a_self_generator_while_its_yield_is_used,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls H { !public s: Str }
  sup H {
    !public cor it(&self) -> Gen[&Str] { gen &self.s }
  }
  fun eat(h: H) -> Void { }

  fun f() -> Void {
    let h = H(s=Str::from("owner"))
    let mut g = h.it()
    let x = g.res()
    eat(h)
    case x of {
      is &Str(..) { let n = x.to_uppercase() }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_yield_rebound_to_another_generator_then_the_first_resumed, R"(
  cls H { !public s: Str }
  sup H { !public cor it(&self) -> Gen[&Str] { gen &self.s } }

  fun f() -> Void {
    let h1 = H(s=Str::from("first"))
    let h2 = H(s=Str::from("second"))
    let mut g1 = h1.it()
    let mut g2 = h2.it()
    let mut x = g1.res()
    x = g2.res()
    let y = g1.res()
    case x of {
      is &Str(..) { let n = x.to_uppercase() }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_yield_rebound_to_another_generator_then_the_first_owner_moved, R"(
  cls H { !public s: Str }
  sup H { !public cor it(&self) -> Gen[&Str] { gen &self.s } }

  fun f() -> Void {
    let h1 = H(s=Str::from("first"))
    let h2 = H(s=Str::from("second"))
    let mut g1 = h1.it()
    let mut g2 = h2.it()
    let mut x = g1.res()
    x = g2.res()
    std::mem::ops::drop(g1)
    std::mem::ops::drop(h1)
    case x of {
      is &Str(..) { let n = x.to_uppercase() }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_yield_ended_by_a_resume_then_rebound_then_the_first_owner_moved, R"(
  cls H { !public s: Str }
  sup H { !public cor it(&self) -> Gen[&Str] { gen &self.s } }

  fun f() -> Void {
    let h1 = H(s=Str::from("first"))
    let h2 = H(s=Str::from("second"))
    let mut g1 = h1.it()
    let mut g2 = h2.it()
    let mut x = g1.res()
    std::mem::ops::drop(g1.res())
    x = g2.res()
    std::mem::ops::drop(g1)
    std::mem::ops::drop(h1)
    case x of {
      is &Str(..) { let n = x.to_uppercase() }
      else { }
    }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_move_owner_after_its_generator_while_its_yield_is_used,
  SppMovingEscapingBorrowedMemoryError, R"(
  cls H { !public s: Str }
  sup H { !public cor it(&self) -> Gen[&Str] { gen &self.s } }

  fun f() -> Void {
    let h = H(s=Str::from("owner"))
    let mut g = h.it()
    let x = g.res()
    std::mem::ops::drop(g)
    std::mem::ops::drop(h)
    case x of {
      is &Str(..) { let n = x.to_uppercase() }
      else { }
    }
  }
)");

// A yield rebound by name is still the yield: the next "res" ends it, and the
// new name is moved there, as the first was.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_yield_rebound_by_a_let_then_resumed, R"(
  cor g() -> Gen[Yield=&Str] { gen &Str::from("x") }

  fun f() -> Void {
    let mut a = g()
    let r = a.res()
    let y = r
    let s = a.res()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_yield_rebound_by_a_let_used_after_the_next_resume,
  SppUninitializedMemoryUseError, R"(
  cor g() -> Gen[Yield=&Str] { gen &Str::from("x") }

  fun f() -> Void {
    let mut a = g()
    let r = a.res()
    let y = r
    let s = a.res()
    let z = y
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestAstYieldedBorrow,
  test_valid_memory_yield_rebound_by_an_assignment_then_resumed, R"(
  cor g() -> Gen[Yield=&Str] { gen &Str::from("x") }

  fun f() -> Void {
    let mut a = g()
    let mut b = g()
    let r = a.res()
    let mut y = b.res()
    y = r
    let s = a.res()
  }
)");

// A yield moved into a closure is held by the closure, which may be called
// after any later "res": resuming while the closure holds it is refused.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestAstYieldedBorrow,
  test_invalid_memory_yield_moved_into_a_closure_then_resumed,
  SppMemoryOverlapUsageError, R"(
  cor g() -> Gen[Yield=&Str] { gen &Str::from("x") }

  fun f() -> Void {
    let mut a = g()
    let r = a.res()
    let c = |caps r| -> Void { let z = r }
    let s = a.res()
    c()
  }
)");
