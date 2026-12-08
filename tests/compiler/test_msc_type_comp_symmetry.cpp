#include "test_macros.hpp"

// Type and comp generics are handled alike: a comp pack ("cmp ..ns") is matched, spread, keyed and inferred as a type
// pack ("..Ts") is. Each comp test sits beside its type mirror where one exists.

// A pack is keyed by its elements, so an instance written with one reads each element through its bindings: "(n, 1_uz)"
// with "n" bound to "1_uz" is "(1_uz, 1_uz)", and the two calls below are two types.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_pack_keyed_by_its_elements, R"(
  cls A[cmp ..ns: USize] { }
  fun f[cmp n: USize]() -> A[n, 1_uz] { ret A[n, 1_uz]() }
  fun g() -> Void {
    let a: A[1_uz, 1_uz] = f[1_uz]()
    let b: A[2_uz, 1_uz] = f[2_uz]()
  }
)");

// A bound pack named among other arguments spreads into its elements.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_pack_spread_among_other_arguments, R"(
  cls A[cmp ..ns: USize] { }
  fun f[cmp ..ns: USize]() -> A[0_uz, ns] { ret A[0_uz, ns]() }
  fun g() -> Void {
    let a: A[0_uz, 1_uz, 2_uz] = f[1_uz, 2_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_pack_spread_among_other_arguments, R"(
  cls A[..Ts] { }
  fun f[..Ts]() -> A[S32, Ts] { ret A[S32, Ts]() }
  fun g() -> Void {
    let a: A[S32, Bool, U8] = f[Bool, U8]()
  }
)");

// A sup block over a pack attaches to every instance, of either kind.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_sup_over_a_comp_pack, R"(
  cls A[cmp ..n: Bool] { }
  sup [cmp ..n: Bool] A[n] {
    !public fun f(&self) -> Void { }
  }
  fun g() -> Void {
    let a = A[true, false]()
    a.f()
  }
)");

// A fixed head then a pack: the pack takes what is left, of either kind.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_sup_over_a_fixed_comp_head_and_a_comp_pack, R"(
  cls A[cmp ..n: USize] { }
  sup [cmp m: USize, cmp ..rest: USize] A[m, rest] {
    !public fun f(&self) -> USize { ret m }
  }
  fun g() -> Void {
    let a = A[1_uz, 2_uz, 3_uz]()
    let x = a.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_sup_over_a_fixed_comp_head_and_an_empty_comp_pack, R"(
  cls A[cmp ..n: Bool] { }
  sup [cmp first: Bool, cmp ..rest: Bool] A[first, rest] {
    !public fun f(&self) -> Bool { ret first }
  }
  fun g() -> Void {
    let a = A[true]()
    let x = a.f()
  }
)");

// A pack pattern with a value ahead of it matches element by element.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_sup_over_a_comp_value_then_a_comp_pack, R"(
  cls A[cmp ..ns: USize] { }
  sup [cmp ..ns: USize] A[0_uz, ns] { !public fun m(&self) -> Void { } }
  fun g() -> Void {
    let a = A[0_uz, 1_uz, 2_uz]()
    a.m()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_sup_over_a_comp_value_then_a_comp_pack_not_matched,
  SppIdentifierUnknownError, R"(
  cls A[cmp ..ns: USize] { }
  sup [cmp ..ns: USize] A[0_uz, ns] { !public fun m(&self) -> Void { } }
  fun g() -> Void {
    let a = A[1_uz, 2_uz]()
    a.m()
    std::mem::ops::drop(a)
  }
)");

// A pack of the other kind matches nothing.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_type_pack_sup_over_a_comp_pack_class,
  SppIdentifierUnknownError, R"(
  cls A[..Ts] { }
  sup [..Ts] A[Ts] {
    !public fun f(&self) -> Void { }
  }
  cls B[cmp ..n: Bool] { }
  fun g() -> Void {
    let b = B[true, false]()
    b.f()
  }
)");

// A type and a comp pack side by side.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_sup_over_a_type_then_a_comp_pack, R"(
  cls E[T, cmp ..n: T] { }
  sup [T, cmp ..n: T] E[T, n] {
    !public fun f(&self) -> Void { }
  }
  fun g() -> Void {
    let e = E[Bool, true, false]()
    e.f()
  }
)");

// Inference reads a recorded pack element by element, for either kind.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_infer_a_comp_head_from_a_recorded_comp_pack, R"(
  cls A[cmp ..ns: USize] { }
  fun first[cmp f: USize, cmp ..r: USize](a: A[f, r]) -> USize {
    ret f
  }
  fun g() -> Void { let x = first(A[1_uz, 2_uz, 3_uz]()) }
)");

// A pack nothing binds is empty, of either kind: given no arguments, not "[]". An empty pack's type is written bare.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_unbound_type_pack_is_empty, R"(
  cls B[..Ts] { }
  fun h[..Ts]() -> B[Ts] { ret B[Ts]() }
  fun g() -> Void {
    let b: B = h()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_unbound_comp_pack_is_empty, R"(
  cls A[cmp ..ns: USize] { }
  fun f[cmp ..ns: USize]() -> A[ns] { ret A[ns]() }
  fun g() -> Void {
    let a: A = f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_bare_pack_class_is_empty, R"(
  cls A[cmp ..ns: USize] { }
  cls B[..Ts] { }
  fun g() -> Void {
    let a: A = A()
    let b: B = B()
  }
)");

// A comp-generic abstract method is implemented by an extension, as a type-generic one is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_generic_abstract_method_implemented, R"(
  cls Shape[cmp n: USize] { }
  sup [cmp n: USize] Shape[n] {
    !public
    !abstract_method
    fun area(&self, a: Arr[S32, n]) -> S32 { }
  }
  cls Sq { }
  sup Sq ext Shape[4_uz] {
    fun area(&self, a: Arr[S32, 4_uz]) -> S32 { ret 0 }
  }
  fun g() -> Void {
    let s = Sq()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_generic_abstract_method_implemented, R"(
  cls Shape[T] { }
  sup [T] Shape[T] {
    !public
    !abstract_method
    fun area(&self, a: T) -> S32 { }
  }
  cls Sq { }
  sup Sq ext Shape[S32] {
    fun area(&self, a: S32) -> S32 { ret 0 }
  }
  fun g() -> Void {
    let s = Sq()
  }
)");

// A comp operator expression as an argument is analysed on a copy (analysing it desugars it), and the memory check
// looks at the same thing: it crashed on the desugared call it never made.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_operator_argument_with_a_defaulted_comp_parameter, R"(
  fun g[cmp n: USize, cmp m: USize = n + 1_uz]() -> USize { ret m }
  fun h[cmp n: USize]() -> USize { ret g[n + 5_uz]() }
  fun k() -> Void { let x = h[1_uz]() }
)");

// A pack that doubles each time it is passed on grows faster than the instantiation depth limit catches it: its size
// bounds it ("SpelledSizeOf"), counted per element for either kind. A comp pack counted as one argument grew until the
// compiler ran out of memory.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_comp_pack_doubling_is_bounded,
  SppGenericInstantiationDepthError, R"(
  fun f[cmp ..ns: USize]() -> Void {
    f[ns, ns]()
  }
  fun g() -> Void { f[1_uz]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_type_pack_doubling_is_bounded,
  SppGenericInstantiationDepthError, R"(
  fun f[..Ts]() -> Void {
    f[Ts, Ts]()
  }
  fun g() -> Void { f[S32]() }
)");

// A comp value named through a type ("Box[T]::n") is read through that type's parameters, as a type naming them is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_value_named_through_a_generic_owner_type, R"(
  cls Box[T] { }
  sup [T] Box[T] { !public cmp n: USize = 4_uz }
  cls A[cmp m: USize] { }
  sup [cmp m: USize] A[m] {
    !public fun get(&self) -> USize { ret m }
  }
  cls Outer[T] { !public a: A[Box[T]::n] }
  fun g() -> Void {
    let o = Outer[S32]()
    let x: USize = o.a.get()
    let y: A[4_uz] = o.a
  }
)");

// A class over a comp pack, named with a parameter among its elements, is made from its identity, as one over a type
// pack is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_pack_instance_named_inside_a_generic_class, R"(
  cls A[cmp ..ns: USize] { }
  sup [cmp ..ns: USize] A[ns] {
    !public fun f(&self) -> Void { }
  }
  cls B[cmp n: USize] { !public a: A[n, 2_uz, 3_uz] }
  fun g() -> Void {
    let b = B[1_uz]()
    b.a.f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_pack_instance_named_inside_a_generic_class, R"(
  cls A[..Ts] { }
  sup [..Ts] A[Ts] {
    !public fun f(&self) -> Void { }
  }
  cls B[T] { !public a: A[T, Bool, U8] }
  fun g() -> Void {
    let b = B[S32]()
    b.a.f()
  }
)");

// A method called inside a block on its own class with the block's parameters swapped.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_params_swapped_receiver_inside_own_block, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] {
    !public fun nothing(self) -> Bool { ret true }
    !public fun test() -> Bool { ret P[b, a]().nothing() }
  }
  fun g() -> Void {
    let x = P[1_uz, 2_uz]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_params_swapped_receiver_inside_own_block, R"(
  cls Q[A, B] { }
  sup [A, B] Q[A, B] {
    !public fun nothing(self) -> Bool { ret true }
    !public fun test() -> Bool { ret Q[B, A]().nothing() }
  }
  fun g() -> Void {
    let x = Q[S32, Bool]::test()
  }
)");

// Its result type is the method's return type with the swap applied: "P[b, a]" flipped is "P[a, b]", never "P[b, a]"
// again. The block instance names its bound parameters by their values, which here are the block's own parameters
// permuted, so the receiver's match must not read them back as its variables.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_params_swapped_receiver_result_type_inside_own_block, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] {
    !public fun flip(self) -> P[b, a] { ret P[b, a]() }
    !public fun test() -> P[a, b] { ret P[b, a]().flip() }
  }
  fun g() -> Void {
    let x = P[1_uz, 2_uz]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_params_swapped_receiver_result_type_inside_own_block, R"(
  cls Q[A, B] { }
  sup [A, B] Q[A, B] {
    !public fun flip(self) -> Q[B, A] { ret Q[B, A]() }
    !public fun test() -> Q[A, B] { ret Q[B, A]().flip() }
  }
  fun g() -> Void {
    let x = Q[S32, Bool]::test()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_comp_params_swapped_receiver_result_type_unswapped,
  SppTypeMismatchError, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] {
    !public fun flip(self) -> P[b, a] { ret P[b, a]() }
    !public fun test() -> P[b, a] { ret P[b, a]().flip() }
  }
  fun g() -> Void {
    let x = P[1_uz, 2_uz]::test()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_type_params_swapped_receiver_result_type_unswapped,
  SppTypeMismatchError, R"(
  cls Q[A, B] { }
  sup [A, B] Q[A, B] {
    !public fun flip(self) -> Q[B, A] { ret Q[B, A]() }
    !public fun test() -> Q[B, A] { ret Q[B, A]().flip() }
  }
  fun g() -> Void {
    let x = Q[S32, Bool]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_params_swapped_receiver_flipped_twice, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] {
    !public fun flip(self) -> P[b, a] { ret P[b, a]() }
    !public fun test() -> P[b, a] { ret P[b, a]().flip().flip() }
  }
  fun g() -> Void {
    let x = P[1_uz, 2_uz]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_params_swapped_receiver_static_call, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] {
    !public fun make() -> Self { ret Self() }
    !public fun flip(self) -> P[b, a] { ret P[b, a]() }
    !public fun test() -> P[a, b] { ret P[b, a]::make().flip() }
  }
  fun g() -> Void {
    let x = P[1_uz, 2_uz]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_params_swapped_receiver_method_with_own_generic, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] {
    !public fun pair_with[cmp c: USize](self) -> P[b, c] { ret P[b, c]() }
    !public fun test() -> P[a, 7_uz] { ret P[b, a]().pair_with[7_uz]() }
  }
  fun g() -> Void {
    let x = P[1_uz, 2_uz]::test()
  }
)");

// A rotation of three, where no parameter maps back to itself after one step.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_params_rotated_receiver_result_type, R"(
  cls R[cmp a: USize, cmp b: USize, cmp c: USize] { }
  sup [cmp a: USize, cmp b: USize, cmp c: USize] R[a, b, c] {
    !public fun rot(self) -> R[b, c, a] { ret R[b, c, a]() }
    !public fun test() -> R[c, a, b] { ret R[b, c, a]().rot() }
  }
  fun g() -> Void {
    let x = R[1_uz, 2_uz, 3_uz]::test()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_comp_params_rotated_receiver_result_type_unrotated,
  SppTypeMismatchError, R"(
  cls R[cmp a: USize, cmp b: USize, cmp c: USize] { }
  sup [cmp a: USize, cmp b: USize, cmp c: USize] R[a, b, c] {
    !public fun rot(self) -> R[b, c, a] { ret R[b, c, a]() }
    !public fun test() -> R[b, c, a] { ret R[b, c, a]().rot() }
  }
  fun g() -> Void {
    let x = R[1_uz, 2_uz, 3_uz]::test()
  }
)");

// A type parameter beside the swapped comp ones, as a matrix's transpose is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_mixed_params_swapped_receiver_result_type, R"(
  cls M[T, cmp n: USize, cmp m: USize] { }
  sup [T, cmp n: USize, cmp m: USize] M[T, n, m] {
    !public fun transposed(self) -> M[T, m, n] { ret M[T, m, n]() }
    !public fun from_cols() -> Self { ret M[T, m, n]().transposed() }
  }
  fun g() -> Void {
    let x = M[S32, 2_uz, 3_uz]::from_cols()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_mixed_params_swapped_receiver_result_type_unswapped,
  SppTypeMismatchError, R"(
  cls M[T, cmp n: USize, cmp m: USize] { }
  sup [T, cmp n: USize, cmp m: USize] M[T, n, m] {
    !public fun transposed(self) -> M[T, m, n] { ret M[T, m, n]() }
    !public fun from_cols() -> M[T, m, n] { ret M[T, m, n]().transposed() }
  }
  fun g() -> Void {
    let x = M[S32, 2_uz, 3_uz]::from_cols()
  }
)");

// A block whose super class names its own class swapped: attaching it to "P[1, 2]" binds "a" and "b" at once, so the
// super class is "Tr[P[2, 1]]".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_comp_params_swapped_in_own_super_class, R"(
  cls Tr[X] { }
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] ext Tr[P[b, a]] { }
  fun h[X: Tr[P[2_uz, 1_uz]]](x: X) -> Void { }
  fun g() -> Void {
    h(P[1_uz, 2_uz]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_comp_params_swapped_in_own_super_class_unswapped,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Tr[X] { }
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize] P[a, b] ext Tr[P[b, a]] { }
  fun h[X: Tr[P[1_uz, 2_uz]]](x: X) -> Void { }
  fun g() -> Void {
    h(P[1_uz, 2_uz]())
  }
)");

// The type form of the permuted receiver with the arguments built from the parameters ("Box[B]"), made or not yet
// made when the instance binds them, and through an alias: each binds to the asker's parameter, never to a binding
// the same instance made before it.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_params_swapped_nested_receiver_result_type, R"(
  cls Q[A, B] { }
  cls Box[X] { }
  sup [A, B] Q[A, B] {
    !public fun flip(self) -> Q[B, A] { ret Q[B, A]() }
    !public fun test() -> Q[A, Box[B]] { ret Q[Box[B], A]().flip() }
  }
  fun g() -> Void {
    let x = Q[S32, Bool]::test()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTypeCompSymmetry,
  test_invalid_type_params_swapped_nested_receiver_result_type_unswapped,
  SppTypeMismatchError, R"(
  cls Q[A, B] { }
  cls Box[X] { }
  sup [A, B] Q[A, B] {
    !public fun flip(self) -> Q[B, A] { ret Q[B, A]() }
    !public fun test() -> Q[Box[B], A] { ret Q[Box[B], A]().flip() }
  }
  fun g() -> Void {
    let x = Q[S32, Bool]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_params_swapped_unmade_nested_receiver_result_type, R"(
  cls Q[A, B] { }
  cls Box[X] { }
  sup [A, B] Q[A, B] {
    !public fun flip(self) -> Q[B, A] { ret Q[B, A]() }
    !public fun test() -> Q[Box[Box[A]], Box[Box[B]]] { ret Q[Box[Box[B]], Box[Box[A]]]().flip() }
  }
  fun g() -> Void {
    let x = Q[S32, Bool]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_params_swapped_aliased_receiver_result_type, R"(
  cls Q[A, B] { }
  cls Box[X] { }
  type Boxed[Y] = Box[Y]
  sup [A, B] Q[A, B] {
    !public fun flip(self) -> Q[B, A] { ret Q[B, A]() }
    !public fun test() -> Q[A, Boxed[B]] { ret Q[Boxed[B], A]().flip() }
  }
  fun g() -> Void {
    let x = Q[S32, Bool]::test()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTypeCompSymmetry,
  test_valid_type_params_rotated_receiver_result_type, R"(
  cls R[A, B, C] { }
  sup [A, B, C] R[A, B, C] {
    !public fun rot(self) -> R[B, C, A] { ret R[B, C, A]() }
    !public fun test() -> R[C, A, B] { ret R[B, C, A]().rot() }
  }
  fun g() -> Void {
    let x = R[S32, Bool, Str]::test()
  }
)");
