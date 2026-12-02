#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_duplicate_named_argument,
  SppIdentifierDuplicateError, R"(
  fun f(a: Bool, b: Bool) -> Void { }

  fun g() -> Void {
    f(a=true, a=false)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_argument_order,
  SppOrderInvalidError, R"(
  fun f(a: Bool, b: Bool) -> Void { }

  fun g() -> Void {
    f(a=true, false)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_tuple_expansion,
  SppExpansionOfNonTupleError, R"(
  fun f(a: Bool, b: Bool) -> Void { }

  fun g() -> Void {
    let x = 1
    f(..x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_tuple_expansion, R"(
  fun f(a: Bool, b: Bool) -> Void { }

  fun g() -> Void {
    let x = (true, false)
    f(..x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_mixed_positional_and_keyword_order, R"(
  fun f(a: Bool, b: Bool) -> Void { }

  fun g() -> Void {
    f(true, b=false)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_multiple_keyword_args, R"(
  fun f(a: Bool, b: Bool) -> Void { }

  fun g() -> Void {
    f(b=false, a=true)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_value_and_mut_attr,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut A, b: &mut Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a, &mut a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mov_value_and_mov_attr,
  SppUninitializedMemoryUseError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: A, b: Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(a, a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_ref_value_and_mov_attr,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Str
    !public b: Str
  }

  fun f(a: &A, b: Str) -> Void { }

  fun g(a: A) -> Void {
    f(&a, a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_value_and_mov_attr,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Str
    !public b: Str
  }

  fun f(a: &mut A, b: Str) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a, a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_ref_value_and_mut_attr,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &A, b: &mut Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&a, &mut a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_value_and_ref_attr,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut A, b: &Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a, &a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mov_value_and_mut_attr,
  SppUninitializedMemoryUseError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: A, b: &mut Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(a, &mut a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mov_value_and_ref_attr,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut A, b: &Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a, &a.b)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_attr_and_mut_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut Bool, b: &mut A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a.b, &mut a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_ref_attr_and_mov_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &Bool, b: A) -> Void { }

  fun g(a: A) -> Void {
    f(&a.b, a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_attr_and_mov_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut Bool, b: A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a.b, a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_ref_attr_and_mut_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &Bool, b: &mut A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&a.b, &mut a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_attr_and_ref_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut Bool, b: &A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a.b, &a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mov_attr_and_mut_value,
  SppPartiallyInitializedMemoryUseError, R"(
  cls A {
    !public a: Str
    !public b: Str
  }

  fun f(a: Str, b: &mut A) -> Void { }

  fun g(mut a: A) -> Void {
    f(a.b, &mut a)
    std::mem::ops::drop(a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mov_attr_and_ref_value,
  SppPartiallyInitializedMemoryUseError, R"(
  cls A {
    !public a: Str
    !public b: Str
  }

  fun f(a: Str, b: &A) -> Void { }

  fun g(mut a: A) -> Void {
    f(a.b, &a)
    std::mem::ops::drop(a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_value_and_mut_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut A, b: &mut A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a, &mut a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_ref_value_and_mov_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &A, b: A) -> Void { }

  fun g(a: A) -> Void {
    f(&a, a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_value_and_mov_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut A, b: A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a, a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_ref_value_and_mut_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &A, b: &mut A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&a, &mut a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mut_value_and_ref_value,
  SppMemoryOverlapUsageError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut A, b: &A) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a, &a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mov_value_and_mut_value,
  SppUninitializedMemoryUseError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: A, b: &mut A) -> Void { }

  fun g(mut a: A) -> Void {
    f(a, &mut a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_overlap_mov_value_and_ref_value,
  SppUninitializedMemoryUseError, R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: A, b: &A) -> Void { }

  fun g(a: A) -> Void {
    f(a, &a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_ref_value_and_ref_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &A, b: &Bool) -> Void { }

  fun g(a: A) -> Void {
    f(&a, &a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_ref_attr_and_ref_value,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &Bool, b: &A) -> Void { }

  fun g(a: A) -> Void {
    f(&a.b, &a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_ref_value_and_ref_value,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &A, b: &A) -> Void { }

  fun g(a: A) -> Void {
    f(&a, &a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_non_overlap_mut_attr_ref_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut Bool, b: &Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a.a, &a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_ref_attr_and_mut_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &Bool, b: &mut Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&a.a, &mut a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_mut_attr_and_mut_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut Bool, b: &mut Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a.a, &mut a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_ref_attr_and_ref_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &Bool, b: &Bool) -> Void { }

  fun g(a: A) -> Void {
    f(&a.a, &a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_mov_attr_and_ref_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: Bool, b: &Bool) -> Void { }

  fun g(a: A) -> Void {
    f(a.a, &a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_mov_attr_and_mut_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: Bool, b: &mut Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(a.a, &mut a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_ref_attr_and_mov_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &Bool, b: Bool) -> Void { }

  fun g(a: A) -> Void {
    f(&a.a, a.b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_overlap_mut_attr_and_mov_attr,
  R"(
  cls A {
    !public a: Bool
    !public b: Bool
  }

  fun f(a: &mut Bool, b: Bool) -> Void { }

  fun g(mut a: A) -> Void {
    f(&mut a.a, a.b)
  }
)");

// What the arguments before it borrow stays borrowed while a later argument is evaluated ("Loan::InCall").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_nested_argument_moves_what_an_earlier_argument_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun eat(s: Str) -> Str { ret s }
  fun k(a: &Str, b: Str) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    k(&s, eat(s))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_nested_argument_moves_what_an_earlier_holder_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun eat(s: Str) -> Void { }
  fun g(c: &std::function::FunRef[(), Void], v: Void) -> Void { }

  fun f() -> Void {
    let s = Str::from("a")
    let c = |caps &s| { let n = s }
    g(&c, eat(s))
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_nested_argument_overwrites_what_an_earlier_argument_borrows,
  SppMovingEscapingBorrowedMemoryError, R"(
  fun k(a: &Str, b: U32) -> Void { }

  fun f() -> Void {
    let mut s = Str::from("a")
    k(&s, {
      s = Str::from("b")
      1_u32
    })
  }
)");

// A "&mut" nested in a later argument runs to its end before the call: a borrow of a whole place or an inline field
// made by an earlier argument still points at that place, which the call then reads as it is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_nested_argument_mutably_borrows_a_place_an_earlier_argument_borrows, R"(
  fun k(a: &Str, b: U32) -> Void { }
  fun set(s: &mut Str) -> U32 { ret 1_u32 }

  fun f() -> Void {
    let mut s = Str::from("a")
    k(&s, set(&mut s))
  }
)");

// A borrow into storage reached through an owner ("v[i]", a "Single"'s contents, a variant's payload) would dangle if a
// "&mut" nested in a later argument replaced that storage ("Vec" growing reallocates its buffer).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_nested_argument_mutably_borrows_the_owner_of_an_earlier_element_borrow,
  SppMemoryOverlapUsageError, R"(
  fun k(a: &U64, b: U32) -> Void { }
  fun grow(v: &mut Vec[U64]) -> U32 {
    v.append(9_u64)
    ret 1_u32
  }

  fun f() -> Void {
    let mut v = Vec[U64]()
    v.append(42_u64)
    k(v[0_uz], grow(&mut v))
  }
)");

// Todo: the same through parentheses ("(v[0])") compiles: "RefuseReplacingCallLoans" reads the loan's site AST, which is
//  the parenthesised expression. The place recording the owner ("borrow-loan-simplify.md" 4.1) fixes it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_nested_argument_mutably_borrows_the_owner_of_a_parenthesised_element_borrow,
  SppMemoryOverlapUsageError, R"(
  fun k(a: &U64, b: U32) -> Void { }
  fun grow(v: &mut Vec[U64]) -> U32 {
    v.append(9_u64)
    ret 1_u32
  }

  fun f() -> Void {
    let mut v = Vec[U64]()
    v.append(42_u64)
    k((v[0_uz]), grow(&mut v))
  }
)");

// The same inside a method, through "self": the receiver of the generated forwarding call is a projection, so the
// "&mut self" method called on it is what is judged.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_invalid_nested_method_mutably_borrows_self_owning_an_earlier_element_borrow,
  SppMemoryOverlapUsageError, R"(
  fun k(a: &U64, b: U32) -> Void { }

  cls Bag {
    !public buf: Vec[U64]
  }

  sup Bag {
    fun grow(&mut self) -> U32 {
      self.buf.append(9_u64)
      ret 1_u32
    }

    fun bad(&mut self) -> Void {
      k(self.buf[0_uz], self.grow())
    }
  }
)");

// A "&self" method nested the same way only reads: "self.buf[0]" stays put.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_nested_method_reads_self_owning_an_earlier_element_borrow, R"(
  fun k(a: &U64, b: USize) -> Void { }

  cls Bag {
    !public buf: Vec[U64]
  }

  sup Bag {
    fun size(&self) -> USize {
      ret self.buf.len()
    }

    fun ok(&mut self) -> Void {
      k(self.buf[0_uz], self.size())
    }
  }
)");

// Arguments are evaluated before the call uses what it borrows: a later one may read what an earlier one borrows.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionCallArgumentGroupAst,
  test_valid_nested_argument_reads_what_an_earlier_argument_borrows, R"(
  fun k(a: &mut Str, b: U64) -> Void { }
  fun ln(a: &Str) -> U64 { ret 1_u64 }

  fun f() -> Void {
    let mut s = Str::from("a")
    k(&mut s, ln(&s))
    let mut v = Vec[U64]()
    v.append(v.len())
  }
)");
