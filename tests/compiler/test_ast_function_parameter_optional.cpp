#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_function_parameter_optional_invalid_type,
  SppTypeMismatchError, R"(
  fun f(a: Bool = 1) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_function_parameter_optional_invalid_ast,
  SppInvalidPrimaryExpressionError, R"(
  fun f(a: Bool = Bool) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional, R"(
  fun f(a: Bool = true) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_non_copyable_default, R"(
  fun f(a: Str = Str::from("hello")) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_expression_default, R"(
  fun f(a: S32 = 1 + 2) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_variant_default, R"(
  fun f(a: Opt[S32] = None) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_function_parameter_optional_variant_default_not_member,
  SppTypeMismatchError, R"(
  fun f(a: Opt[S32] = true) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_omitted_at_call_site, R"(
  fun f(a: S32 = 5) -> S32 { ret a }

  fun g() -> Void {
    let x = f()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_call_default_omitted_by_an_earlier_caller, R"(
  cls A { }
  fun g() -> Void {
    h()
  }
  fun make() -> A { ret A() }
  fun h(x: A = make()) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_call_default_omitted_by_a_later_caller, R"(
  cls A { }
  fun make() -> A { ret A() }
  fun h(x: A = make()) -> Void {
  }
  fun g() -> Void {
    h()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_method_parameter_optional_call_default_omitted, R"(
  cls A { }
  sup A {
    !public fun make() -> A { ret A() }
    !public fun m(&self, other: A = A::make()) -> Void { }
  }
  fun g() -> Void {
    let a = A()
    a.m()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_generic_function_parameter_optional_call_default_omitted, R"(
  cls A { }
  fun make() -> A { ret A() }
  fun h[T](x: A = make()) -> Void {
  }
  fun g() -> Void {
    h[S32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_generic_method_parameter_optional_default_names_a_private_helper, R"(
  cls A { }
  sup A {
    fun helper() -> A { ret A() }
    !public fun m[T](&self, x: A = A::helper()) -> Void { }
  }
  fun g() -> Void {
    let a = A()
    a.m[S32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_case_default, R"(
  fun f(a: S32 = case true { 1_s32 } else { 2_s32 }) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_is_default, R"(
  fun g() -> Str or Bool { ret false }
  fun f(a: Bool = g() is Str(..)) -> Void { }
)");

// It never finishes, so it is a value of any type.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_endless_loop_default, R"(
  fun f(a: S32 = loop true { }) -> Void { }
  fun g() -> Void { f() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_function_parameter_optional_ret_in_a_scope_default,
  SppInvalidDefaultValueError, R"(
  fun f(a: S32 = { ret 1_s32 }) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_function_parameter_optional_early_return_default,
  SppInvalidDefaultValueError, R"(
  fun g() -> Opt[S32] { ret Some(val=1_s32) }
  fun f(a: S32 = g()?) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_case_nested_in_an_argument_default, R"(
  fun g(x: S32) -> S32 { ret x }
  fun f(a: S32 = g(case true { 1_s32 } else { 2_s32 })) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_scope_default, R"(
  fun f(a: S32 = {
    let x = 1_s32
    x
  }) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_closure_default, R"(
  fun f(a: FunRef[(S32,), S32] = |x: S32| { ret x }) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_block_nested_in_an_argument_default, R"(
  fun g(x: S32) -> S32 { ret x }
  fun f(a: S32 = g({ 1_s32 })) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_tuple_default, R"(
  fun f(a: (S32, Bool) = (1_s32, true)) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_async_default, R"(
  fun g() -> S32 { ret 1_s32 }
  fun f(a: Fut[S32] = async g()) -> Void { std::mem::ops::drop(a) }
)");

// What a default opens a scope or makes a temporary for is run in each call taking it.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_scoped_defaults_taken_by_two_callers, R"(
  fun one() -> S32 { ret 1_s32 }
  fun f(
    a: S32 = {
      let x = one()
      x + 1_s32
    },
    b: S32 = case one() == 1_s32 { 1_s32 } else { 2_s32 },
    c: Bool = 0_s32 < one() < 3_s32,
    d: Bool = 0_s32 < one() < one() < 9_s32) -> S32 { ret a + b }
  fun g() -> S32 { ret f() + f() }
  fun h() -> S32 { ret f(a=1) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_closure_default_with_a_local_taken_by_two_callers, R"(
  fun f(a: FunRef[(S32,), S32] = |x: S32| {
    let y = x + 1_s32
    ret y
  }) -> S32 { ret a(1_s32) }
  fun g() -> S32 { ret f() }
  fun h() -> S32 { ret f() + f() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_scoped_default_naming_generics, R"(
  fun f[T, cmp n: S32](x: T, a: S32 = {
    let y = n
    y + 1_s32
  }, b: Vec[T] = {
    let v = Vec[T]::new()
    v
  }) -> S32 { ret a }
  fun g() -> S32 { ret f[S32, 1](1_s32) + f[Bool, 2](true) }
)");

// A "ret" in a closure leaves the closure, not the call the default is run in.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_early_return_in_a_closure_default, R"(
  fun one() -> Opt[S32] { ret Some(val=1_s32) }
  fun f(a: FunRef[(), Opt[S32]] = || -> Opt[S32] {
    let x = one()?
    ret Some(val=x)
  }) -> Void { }
  fun g() -> Void { f() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_scoped_default_naming_another_parameter,
  SppDefaultValueNamesParameterError, R"(
  fun g(a: S32, b: S32 = { a }) -> S32 { ret b }
)");

// The block's own "n", not the function's.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_block_shadowing_a_generic_parameter, R"(
  fun g[cmp n: USize](a: USize = {
    let n = n + 5_uz
    n
  }) -> USize { ret a }

  fun f() -> Void {
    let a = g[4_uz]()
  }
)");

// A default is analysed in the callee's scope but copied into each call, so a default naming another parameter is
// resolved in the caller: "g(1)" below passed the caller's "a" (99) as "b".
// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_naming_another_parameter,
  SppDefaultValueNamesParameterError, R"(
  fun g(a: S32, b: S32 = a) -> S32 { ret b }

  fun f() -> S32 {
    let a = 99
    ret g(1)
  }
)");

// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_naming_another_parameter_unknown_at_the_call,
  SppDefaultValueNamesParameterError, R"(
  fun g(a: S32, b: S32 = a) -> S32 { ret b }

  fun f() -> S32 {
    ret g(1)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_naming_a_comp_generic_parameter, R"(
  fun g[cmp n: S32](b: S32 = n) -> S32 { ret b }

  fun f() -> S32 {
    ret g[5]()
  }
)");

// A default naming the function's generics is read by identity at each instantiation, nested ones too.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_default_with_a_nested_generic, R"(
  fun f[T](a: T, b: Vec[Vec[T]] = Vec[Vec[T]]::new()) -> Vec[Vec[T]] {
    ret b
  }
  fun g() -> Void {
    let v: Vec[Vec[S32]] = f(1_s32)
  }
)");

// A caller with a generic spelled like the callee's: the default names the callee's, by identity, not by spelling.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_default_with_a_caller_generic_of_the_same_name, R"(
  fun f[T](a: T, b: Vec[T] = Vec[T]::new()) -> Vec[T] {
    ret b
  }
  fun g[T](x: T) -> Vec[S32] {
    ret f(1_s32)
  }
  fun h() -> Void {
    let v = g(true)
  }
)");

// A default naming a generic owner's parameter, inherited by the method, read in the owner's instantiation.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_default_naming_an_inherited_generic, R"(
  cls Box[T] { }
  sup [T] Box[T] {
    !public fun make(&self, v: Vec[T] = Vec[T]::new()) -> Vec[T] { ret v }
  }
  fun f(b: &Box[S32]) -> Void {
    let v: Vec[S32] = b.make()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_generic_function_defaults_with_postfix_operators, R"(
  cmp arr: Arr[S32, 2_uz] = [1_s32, 2_s32]
  fun get[cmp n: S32]() -> S32 { ret n }
  fun one() -> S32 { ret 1_s32 }
  fun make() -> Fut[S32] { ret async one() }
  fun f[T](
    x: T,
    a: S32 = get[3_s32](),
    b: S32 = make().await,
    c: S32 = arr[0_uz]@,
    d: USize = arr[0_uz to 1_uz].len(),
    e: Bool = true.not,
    t: S32 = (1_s32, 2_s32).1) -> T {
    ret x
  }
  fun g() -> Void {
    let y = f(true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_array_holding_a_case_default, R"(
  fun f(a: Arr[S32, 2_uz] = [1_s32, case true { 1_s32 } else { 2_s32 }]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_parameter_optional_tuple_holding_a_case_default, R"(
  fun f(a: (S32, S32) = (1_s32, case true { 1_s32 } else { 2_s32 })) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_generic_function_default_resuming_a_temporary_generator, R"(
  cor nums() -> Gen[Yield=S32, Send=Bool] {
    let sent = gen 1_s32
  }
  fun f[T](x: T, a: S32 or std::generator::GenDone = nums().res(true)) -> T {
    ret x
  }
  fun g() -> Void {
    let b = f(true)
  }
)");

// Each call leaving out a default reading through a "GenOnce" (a forwarded
// read, "x[i]") makes that default's frame in itself: the frame of the first
// caller was shared with the rest, its symbol and slot another function's.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_default_through_a_forwarded_read_taken_by_two_callers, R"(
  cls Inner { !public n: U64 }
  cls Holder { !public inner: Inner }
  sup Holder ext std::ops::fwd::FwdRef[Inner] {
    cor fwd_ref(&self) -> std::generator::GenOnce[&Inner] { gen &self.inner }
  }
  fun f(a: U64 = Holder(inner=Inner(n=1_u64)).n) -> U64 { ret a }
  fun g() -> U64 { ret f() }
  fun h() -> U64 { ret f() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_function_default_through_an_index_taken_by_two_callers, R"(
  cmp arr: Arr[S32, 2_uz] = [1_s32, 2_s32]
  fun f(c: S32 = arr[0_uz]@) -> S32 { ret c }
  fun g() -> S32 { ret f() }
  fun h() -> S32 { ret f() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_generic_function_default_through_a_forwarded_read_taken_by_two_callers, R"(
  cls Inner { !public n: U64 }
  cls Holder { !public inner: Inner }
  sup Holder ext std::ops::fwd::FwdRef[Inner] {
    cor fwd_ref(&self) -> std::generator::GenOnce[&Inner] { gen &self.inner }
  }
  fun f[T](x: T, a: U64 = Holder(inner=Inner(n=1_u64)).n) -> T { ret x }
  fun g() -> Bool { ret f(true) }
  fun h() -> S32 { ret f(1_s32) }
  fun k() -> Bool { ret f(false) }
)");

// A bad default is an error where it is written, whichever comes first: not a
// reason the call leaving it out fits no overload.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_of_an_overload_called_before_it,
  SppTypeMismatchError, R"(
  fun g() -> Void {
    let a = f(true)
  }
  fun f(y: Bool, x: S32 = "a") -> S32 { ret x }
  fun f(y: Str) -> S32 { ret 1 }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_of_a_method_whose_receiver_is_inferred,
  SppTypeMismatchError, R"(
  cls W[T] { !public a: T }
  sup [T] W[T] { !public fun make(a: T, x: S32 = "a") -> W[T] { ret W[T](a=a) } }
  fun g() -> Void {
    let a = W::make(1_u32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_that_runs_its_own_function, R"(
  cls Box[T, cmp n: U32] { !public a: T }
  sup [T, cmp n: U32] Box[T, n] { !public fun value(&self) -> U32 { ret n } }
  cmp fun f(k: U32, x: U32 = Box[U32, f(1_u32, 2_u32)](a=1_u32).value()) -> U32 { ret k + 3_u32 }
)");

// A default that takes itself again never ends (E145), however it gets there.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_that_leaves_itself_out,
  SppDefaultValueTakesItselfError, R"(
  fun f(x: U32 = f()) -> U32 { ret x }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_defaults_that_take_each_other,
  SppDefaultValueTakesItselfError, R"(
  fun f(x: U32 = g()) -> U32 { ret x }
  fun g(x: U32 = f()) -> U32 { ret x }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_that_leaves_itself_out_of_a_generic_call,
  SppDefaultValueTakesItselfError, R"(
  fun f[T](t: T, x: U32 = f(true)) -> U32 { ret x }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_attribute_default_that_takes_itself,
  SppDefaultValueTakesItselfError, R"(
  cls A { !public x: U32 = A().x }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_attribute_and_parameter_defaults_that_take_each_other,
  SppDefaultValueTakesItselfError, R"(
  cls A { !public x: U32 = f() }
  fun f(k: U32 = A().x) -> U32 { ret k }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_that_gives_itself_a_value, R"(
  cls A { !public x: U32 = A(x=1_u32).x }
  fun f(x: U32 = f(2_u32)) -> U32 { ret x }
  fun g(x: U32 = g(true)) -> U32 { ret x }
  fun g(b: Bool, x: U32 = 1_u32) -> U32 { ret x }
  fun h() -> U32 { ret f() + g() + A().x }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_that_takes_itself_on_an_inner_type, R"(
  cls Mk { }
  sup Mk {
    !public
    !virtual_method
    fun m(&self, k: U32 = 1_u32) -> U32 { ret k }
  }
  cls M { }
  sup M ext Mk { fun m(&self, k: U32 = 5_u32) -> U32 { ret k } }
  cls Q[T] { !public t: T }
  sup [T: Mk] Q[T] ext Mk { fun m(&self, k: U32 = T().m()) -> U32 { ret k } }
  fun h(q: &Q[Q[M]]) -> U32 { ret q.m() }
)");

// The parameter's type is what a default goes into, where it is declared and in
// each call.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_array_of_variants, R"(
  fun g(a: [Opt[U32]; 2_uz] = [Some(val=1_u32), None]) -> Void { }

  fun f() -> Void { g() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_block_of_an_array_of_variants, R"(
  fun g(a: [Opt[U32]; 2_uz] = {
    let z = 1_u32
    [None, Some(val=z)]
  }) -> Void { }

  fun f() -> Void { g() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_case_of_arrays_of_variants, R"(
  fun g(a: [Opt[U32]; 2_uz] = case true { [None, Some(val=1_u32)] } else { [Some(val=2_u32), None] }) -> Void { }

  fun f() -> Void { g() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  FunctionParameterOptionalAst,
  test_valid_default_array_of_variants_of_a_generic, R"(
  fun g[T](x: T, a: [Opt[T]; 2_uz] = [None, None]) -> Void { }

  fun f() -> Void { g(1_u32) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_array_of_another_variant,
  SppTypeMismatchError, R"(
  fun g(a: [Opt[U32]; 2_uz] = [Some(val=1_u32), Some(val=false)]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  FunctionParameterOptionalAst,
  test_invalid_default_block_of_another_type,
  SppTypeMismatchError, R"(
  fun g(a: U32 = {
    let z = false
    z
  }) -> U32 { ret a }
)");
