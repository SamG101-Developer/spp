#include "test_macros.hpp"

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Direct,
  test_valid_infer_single_type_param_from_arg, R"(
  fun f[T](a: T) -> T { ret a }

  fun g() -> Void {
    let mut x = f(123)
    x = 456
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Direct,
  test_valid_infer_multiple_type_params, R"(
  fun f[T, U](a: T, b: U) -> (T, U) { ret (a, b) }

  fun g() -> Void {
    let mut x = f(123, true)
    x.0 = 456
    x.1 = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Direct,
  test_valid_infer_same_param_consistent, R"(
  fun f[T](a: T, b: T) -> T {
    ret a
  }

  fun g() -> Void {
    let mut x = f(123, 456)
    x = 789
  }
)");

//
// Inference through structural / nested generic types.
//

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Nested,
  test_valid_infer_from_nested_generic_type, R"(
  fun f[T](a: Vec[T]) -> T {
    ret T()
  }

  fun g() -> Void {
    let mut x = f(Vec[S32]())
    x = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Nested,
  test_valid_infer_from_tuple, R"(
  fun f[T, U](a: (T, U)) -> (T, U) { ret a }

  fun g() -> Void {
    let mut x = f((123, true))
    x = (456, false)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Nested,
  test_valid_infer_from_immutable_borrow, R"(
  fun f[T](a: &T) -> T { ret T() }

  fun g(x: S32) -> Void {
    let mut y = f(&x)
    y = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Nested,
  test_valid_infer_from_mutable_borrow, R"(
  fun f[T](a: &mut T) -> T { ret T() }

  fun g(mut x: S32) -> Void {
    let mut y = f(&mut x)
    y = 123
  }
)");

// FIXED (the test itself wrote "n + 1" for a USize "n" - an unsuffixed literal is an S32 - and had no body)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Nested,
  test_valid_infer_comp_from_array_size, R"(
  fun f[T, cmp n: USize](a: Arr[T, n]) -> Arr[T, n + 1_uz] { std::abort::abort() }

  fun g() -> Void {
    let mut x = f([1, 2, 3])
    x = [4, 5, 6, 7]
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Optional,
  test_valid_infer_optional_default_applied, R"(
  fun f[T, U = Bool](a: T) -> U {
    ret U()
  }

  fun g() -> Void {
    let mut x = f(123)
    x = true
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Optional,
  test_valid_infer_optional_default_override, R"(
  fun f[T, U = Bool](a: T) -> U {
    ret U()
  }

  fun g() -> Void {
    let mut x = f[U=Str](123)
    std::mem::ops::drop(x)
    x = Str::from("hello")
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Mixed,
  test_valid_infer_mixed_explicit_and_inferred, R"(
  fun f[T, U](a: U) -> Void {
  }

  fun g() -> Void {
    f[S32](true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_ObjInit,
  test_valid_infer_class_generic_from_object_initializer, R"(
  cls Box[T] {
    !public val: T
  }

  fun g() -> Void {
    let x = Box(val=123)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Conflict,
  test_invalid_infer_conflicting_type,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: T, b: T) -> Void { }

  fun g() -> Void {
    f(1, true)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Conflict,
  test_valid_infer_same_param_across_different_nesting_depths_low_high,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: T, b: Vec[T]) -> T { ret T() }

  fun g() -> Void {
    f(false, Vec[S32]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Conflict,
  test_valid_infer_same_param_across_different_nesting_depths_high_low,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: Vec[T], b: T) -> T { }

  fun g() -> Void {
    f(Vec[S32](), false)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Conflict,
  test_valid_infer_same_param_across_different_nesting_depths_high_high,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: Vec[T], b: Vec[T]) -> Void { }

  fun g() -> Void {
    f(Vec[S32](), Vec[Bool]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Conflict,
  test_invalid_infer_uninferrable_required_param,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T]() -> Void { }

  fun g() -> Void {
    f()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericInference_NotInferred,
  test_invalid_object_initializer_with_nothing_to_infer_from,
  SppGenericParameterNotInferredError, "Box", R"(
  cls Box[T] {
    val: T
  }

  fun g() -> Void {
    let x = Box()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericInference_NotInferred,
  test_invalid_std_type_initializer_with_nothing_to_infer_from,
  SppGenericParameterNotInferredError, "Pass", R"(
  fun g() -> Res[Void, Bool] {
    ret Pass()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericInference_NotInferred,
  test_invalid_type_annotation_missing_its_generic_argument,
  SppGenericParameterNotInferredError, "Box", R"(
  cls Box[T] {
    val: T
  }

  fun g(b: Box) -> Void {
    std::mem::ops::drop(b)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_NotInferred,
  test_valid_std_type_initializer_with_the_generic_written, R"(
  fun g() -> Res[Void, Bool] {
    ret Pass[Void]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Conflict,
  test_invalid_too_many_explicit_generic_arguments,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: T) -> Void { }

  fun g() -> Void {
    f[S32, Bool](1)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Conflict,
  test_invalid_infer_mixed_explicit_and_inferred_conflict,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[T](a: T) -> Void { }

  fun g() -> Void {
    f[S32](true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_MultiNested,
  test_valid_infer_deeply_nested_generic, R"(
  fun f[T](a: Vec[Vec[T]]) -> T {
    ret T()
  }

  fun g() -> Void {
    let mut x = f(Vec[Vec[S32]]())
    x = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_MultiNested,
  test_valid_infer_nested_generic_inside_tuple, R"(
  fun f[T, U](a: (Vec[T], U)) -> (T, U) {
    ret (T(), U())
  }

  fun g() -> Void {
    let mut x = f((Vec[S32](), true))
    x.0 = 123
    x.1 = false
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_MultiNested,
  test_valid_infer_same_param_across_different_nesting_depths, R"(
  fun f[T](a: T, b: Vec[T]) -> T {
    ret a
  }

  fun g() -> Void {
    let mut x = f(1, Vec[S32]())
    x = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraint,
  test_valid_infer_generic_from_constraint, R"(
  cls MyUType { }
  cls Other[U] { }
  cls Concrete { }
  sup Concrete ext Other[MyUType] { }

  fun f[U, T: Other[U]](x: T) -> U {
    ret U()
  }

  fun g() -> Void {
    let mut x = f(Concrete())
    std::mem::ops::drop(x)
    x = MyUType()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraint,
  test_valid_infer_generic_from_constraint_functional, R"(
  fun f[U, F: FunRef[(), U]](f: F) -> U {
    ret U()
  }

  fun g() -> Void {
    let mut x = f(|| 123)
    x = 456
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_CrossApplication,
  test_valid_cross_application_type_default_references_type_param, R"(
  cls Container[T, U = Vec[T]] {
    !public a: U
  }

  fun g() -> Void {
    let mut x = Container[S32]()
    std::mem::ops::drop(x.a)
    x.a = Vec[S32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_CrossApplication,
  test_valid_cross_application_in_function_inference, R"(
  fun f[T, U = Vec[T]](a: T) -> U {
    ret U()
  }

  fun g() -> Void {
    let mut x = f(123)
    std::mem::ops::drop(x)
    x = Vec[S32]()
  }
)");

// Todo: Commented out - this crashes the compiler rather than failing.
//  segfaults in PostfixExpressionOperatorRuntimeMemberAccessAst::Stage7_AnalyseSemantics - assigning to an attribute
//  whose type is a defaulted generic computed from another parameter ("U = Arr[T, n + 1]").
// SPP_TEST_SHOULD_PASS_SEMANTIC(
//   TestGenericInference_CrossApplication,
//   test_valid_cross_application_type_and_comp, R"(
//     cls Foo[T, cmp n: USize, U = Arr[T, n + 1]] { !public a: U }
//
//     fun g() -> Void {
//         let mut x = Foo[S32, 3_uz]()
//         x.a = [1, 2, 3, 4]
//         std::mem::ops::drop(x)
//     }
// )");

// FIXED (the test itself leaked)
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variant,
  test_valid_infer_from_optional_argument, R"(
  fun f[T](a: Opt[T]) -> T {
    ret T()
  }

  fun g() -> Void {
    let opt: Opt[S32] = Some(val=123)
    let mut x = f(opt)
    x = 456
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variant,
  test_valid_infer_into_variant_return, R"(
  fun f[T](a: T) -> Opt[T] { ret Some(val=a) }

  fun g() -> Void {
    let x = f(123)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Nested,
  test_valid_infer_from_borrow_of_nested_generic, R"(
  fun f[T](a: &Vec[T]) -> T { ret T() }

  fun g(v: Vec[S32]) -> Void {
    let mut x = f(&v)
    x = 123
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variadic,
  test_valid_infer_variadic_type_args_as_pack, R"(
  fun f[..Ts]() -> Void { }

  fun g() -> Void {
    f[S32, Bool]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variadic,
  test_valid_infer_type_from_variadic_function_parameter, R"(
  fun f[T](..a: T) -> Void {
  }

  fun g() -> Void {
    f(1, 2, 3)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraints,
  test_valid_infer_against_constraint_with_self_in_sup_name, R"(
  fun g() -> Void {
    loop x in std::range::Range[S32]::between(0, 5) { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraints,
  test_valid_generic_inherited_method_pins_self_to_implementer, R"(
  cls Base { }

  sup Base {
    !public !abstract_method
    fun speak(&self) -> Void { }

    !public !virtual_method
    fun speak_gen[T](&self) -> Void {
      self.speak()
    }
  }

  cls Derived { }

  sup Derived ext Base {
    fun speak(&self) -> Void { }
  }

  fun g() -> Void {
    let d = Derived()
    d.speak_gen[S32]()
  }
)");

// A generic parameter is registered on a scope, and a fully bound instantiation like "Str[A=GlobalAlloc]" has one
// scope shared by the whole program. Carrying the enclosing scope's generics into that scope stranded them there:
// declaring any generic named "U" - anywhere, in any file - left a "U" registered on "Str", which was then offered
// to every call as a "U=U" argument. Being an argument it outranked inference, so a callee's own "U" never got
// inferred. It took a default value to trigger, because that is what names a concrete type from inside the scope
// the parameter lives in. The name is incidental: this is pinned with "U" because "Opt::map[U, ...]" is the shape
// that broke, but every generic name in the standard library was reachable the same way.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraints,
  test_valid_defaulted_generic_does_not_strand_its_name_on_the_default_type, R"(
  cls Holder[U = Str] { }

  fun g(o: Opt[S32]) -> Void {
    let m = o.map(|x: S32| { x })
  }
)");

// The same sweep carries comp generics in, and they are stranded on a shared instantiation the same way. They do
// less damage, because "Scope::GetGns" skips a comp symbol that is still an unbound parameter, so a stranded
// one is never offered as an argument. That skip has no counterpart on the type branch, which is why the type case
// above had to be stopped at the point the symbol is carried in instead. A comp parameter named like one of the
// standard library's own is the shape that would expose it if that ever stopped holding.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraints,
  test_valid_defaulted_comp_generic_does_not_strand_its_name_on_the_default_type, R"(
  cls HolderW[cmp w: U32 = 5_u32] { }

  fun g() -> Void {
    let a = 1_u32 + 2_u32
    let b = 7_u8 + 1_u8
    let c = 3_uz + 4_uz
  }
)");

// The gap the unbound-parameter skip does not cover: a comp symbol that is bound to a value is offered, so one
// stranded on a shared instantiation would be offered as a real binding rather than an inert identity. Nothing
// reaches it today - this pins the shape that would.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraints,
  test_valid_bound_comp_generic_is_not_stranded_on_a_shared_instantiation, R"(
  cls HolderB[cmp w: U32] {
    !public x: Str
  }

  fun g() -> Void {
    let a = HolderB[5_u32](x=Str::from("q"))
    std::mem::ops::drop(a)
    let b = 1_u32 + 2_u32
    let c = 3_uz + 4_uz
  }
)");

// Polymorphic recursion never terminates on its own - each instantiation asks for a bigger one - so a function
// instantiation is refused (E109) past 64 levels of its own template, or once its arguments spelled out pass 256 nodes
// (doubling reaches that in a handful of levels; real code peaks around 20).
// A function calling itself with arguments naming its own parameter ("f[(T, T)]((x, x))" in "f[T]") is checked
// against its signature by identity ("DeclaredType::InstanceId"), so the template is fine, and the
// recursion is caught by the depth limit once instantiated.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Recursion,
  test_invalid_polymorphic_recursion_through_a_tuple,
  SppGenericInstantiationDepthError, R"(
  fun f[T: std::copy::Copy](x: T) -> Void {
    f[(T, T)]((x, x))
  }

  fun g() -> Void { f(1) }
)");

// Its result too ("DeclaredType::InstanceId"): a template uninstantiated is not rejected.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Recursion,
  test_valid_self_call_naming_its_own_parameter_in_the_template, R"(
  fun f[T: std::copy::Copy](x: T, n: Bool) -> T {
    case n {
      let y: (T, T) = f[(T, T)]((x, x), false)
    }
    ret x
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Recursion,
  test_invalid_polymorphic_recursion_through_mutually_recursive_tuples,
  SppGenericInstantiationDepthError, R"(
  fun f[T: std::copy::Copy](x: T) -> Void {
    g[(T, T)]((x, x))
  }

  fun g[U: std::copy::Copy](y: U) -> Void {
    f[(U, U)]((y, y))
  }

  fun h() -> Void { f(1) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Recursion,
  test_invalid_polymorphic_recursion_through_a_vector,
  SppGenericInstantiationDepthError, R"(
  fun f[T]() -> Void {
    f[Vec[T]]()
  }

  fun g() -> Void { f[S32]() }
)");

// A closure's return type is readable off the closure, but a parameter written as "FunMov[(..), U]" does not infer
// "U" from it. The "F: FunRef[(..), R]" constraint form does.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraint,
  test_valid_infer_closure_return_through_a_function_type_parameter, R"(
  fun h[U](f: FunMov[(S32,), U]) -> U { ret f(1) }

  fun g() -> Void { let b = h(|x: S32| x == 1) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraint,
  test_valid_infer_closure_return_through_a_generic_method, R"(
  cls MapBox[T] { !public v: T }

  sup [T] MapBox[T] {
    !public fun map[U](self, f: FunMov[(T,), U]) -> MapBox[U] {
      let MapBox[T](v) = self
      ret MapBox(v=f(v))
    }
  }

  fun g() -> Void {
    let a = MapBox(v=1)
    let b = a.map(|x: S32| x == 1)
  }
)");

// A parameter's default naming the callee's generics is made once they are solved, from the arguments given: made
// before inference, "Vec[T]::new()" still named the callee's own "T" and inferred it as itself, a conflict.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Optional,
  test_valid_default_naming_a_generic_inferred_from_an_argument, R"(
  fun f[T: Copy](x: T, y: Vec[T] = Vec[T]::new()) -> Vec[T] {
    ret y
  }

  fun g() -> Void {
    let v = f(1_s32)
    let w: Vec[S32] = v
  }
)");

// So a default infers nothing about a generic it only restates.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Optional,
  test_invalid_generic_named_only_by_a_default,
  SppFunctionCallNoValidSignaturesError, R"(
  fun h[T](x: S32, y: Vec[T] = Vec[T]::new()) -> Vec[T] {
    ret y
  }

  fun g() -> Void {
    let v = h(1_s32)
    std::mem::ops::drop(v)
  }
)");

// A pack is bound by the match that reaches it: to the tuple an instance records it as, forwarded as it is.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variadic,
  test_valid_pack_bound_through_a_parameter_type, R"(
  cls P[..Ts] { }

  fun take[..Ts](p: P[Ts]) -> Void {
  }

  fun fwd[..Us](p: P[Us]) -> Void {
    take(p)
  }

  fun g() -> Void {
    take(P[S32, Bool]())
    fwd(P[S32, Bool]())
  }
)");

// And to the arguments past a fixed head, which a positional list spreads back into ("Tup[F, R]" is "Tup[S32, Bool,
// U8]", and with an empty pack "Tup[S32]").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variadic,
  test_valid_pack_after_a_fixed_head_spreads_back, R"(
  fun head[F: Copy, ..R: Copy](t: Tup[F, R]) -> F {
    ret t.0
  }

  fun g() -> Void {
    let a: S32 = head((1_s32, true, 2_u8))
    let b: S32 = head((1_s32,))
  }
)");

// A class other than a tuple records its pack as one argument ("P[Ts=Tup[S32, Bool, U8]]"), which a pattern spreading
// it positionally ("P[F, R]") matches element by element.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variadic,
  test_valid_pack_after_a_fixed_head_of_a_recorded_pack, R"(
  cls P[..Ts] { }

  fun head[F, ..R](p: P[F, R]) -> Void {
  }

  fun g() -> Void {
    head(P[S32, Bool, U8]())
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraint,
  test_valid_infer_through_a_borrowed_closure_parameter, R"(
  fun test[T, F: FunRef[(&T,), Bool]](x: &T, p: F) -> Bool { ret p(x) }
  fun g() -> Void {
    let y = 5_s32
    let b = test(&y, |a: &S32| true)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Constraint,
  test_valid_closure_taking_a_borrow_where_a_mut_borrow_is_given, R"(
  fun test[T, F: FunRef[(&mut T,), Bool]](x: &mut T, p: F) -> Bool { ret p(x) }
  fun g() -> Void {
    let mut y = 5_s32
    let b = test(&mut y, |a: &S32| true)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Constraint,
  test_invalid_closure_taking_a_mut_borrow_where_a_borrow_is_given,
  SppFunctionCallNoValidSignaturesError, R"(
  fun test[T, F: FunRef[(&T,), Bool]](x: &T, p: F) -> Bool { ret p(x) }
  fun g() -> Void {
    let y = 5_s32
    let b = test(&y, |a: &mut S32| true)
  }
)");

// A pack among a variant's members takes the members the others leave, flattened back into the variant.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variant,
  test_valid_infer_a_variant_pack_parameter, R"(
  fun strip[..Rest](x: Bool or Rest) -> Void { }
  fun g() -> Void {
    let v: S32 or Bool = 1_s32
    strip(v)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variant,
  test_valid_infer_a_variant_pack_parameter_of_two, R"(
  fun strip[..Rest](x: Bool or Rest) -> Void { }
  fun g() -> Void {
    let v: S32 or Bool or Str = true
    strip(v)
  }
)");

// A pack given explicitly flattens into the variant ("Bool or S32 or Str"), and each member widens into it.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Variant,
  test_valid_explicit_variant_pack_argument, R"(
  fun f[..Rest](x: Bool or Rest) -> Void { }
  fun g() -> Void {
    f[S32, Str](true)
    f[S32, Str](5_s32)
  }
)");

// A borrow of a type that forwards ("Arr" and "Vec" superimpose "FwdRef[View[T]]") binds the generics of the borrow it
// forwards to, as the argument check accepts it: forwarding is tried last, after the type and its super classes.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Forwarding,
  test_valid_generic_inferred_through_a_forwarded_array, R"(
  fun mk[T: std::clone::Clone](v: &View[T]) -> Vec[T] { ret Vec[T]::from(v) }
  fun g() -> Void {
    let v: Vec[S32] = mk(&[1_s32, 2_s32])
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Forwarding,
  test_valid_generic_inferred_through_a_forwarded_vector, R"(
  fun mk[T: std::clone::Clone](v: &View[T]) -> Vec[T] { ret Vec[T]::from(v) }
  fun g() -> Void {
    let a = Vec[S32]::from(&[1_s32])
    let b: Vec[S32] = mk(&a)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_Forwarding,
  test_valid_generic_inferred_through_a_forwarded_mutable_borrow, R"(
  fun touch[T](v: &mut View[T]) -> Void { }
  fun g() -> Void {
    let mut a = [1_s32, 2_s32]
    touch(&mut a)
  }
)");

// Forwarding needs a borrow on both sides ("&Str" reaches "&StrView", "Str" does not), so a value is not forwarded.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_Forwarding,
  test_invalid_value_not_forwarded_to_a_borrowed_view,
  SppFunctionCallNoValidSignaturesError, R"(
  fun see[T](v: &View[T]) -> Void { }
  fun g() -> Void {
    see([1_s32, 2_s32])
  }
)");

// A static call's receiver written without its arguments ("Vec" in "Vec::from(..)") is inferred from the call's
// arguments: each block of the class declaring the method is a candidate ("InferTemplateReceiver").
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_receiver_inferred_from_the_arguments, R"(
  fun g() -> Void {
    loop i in std::range::Range::between(0_uz, 3_uz) { let j: USize = i }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_receiver_inferred_through_a_forwarded_argument_with_its_defaults, R"(
  fun g() -> Void {
    let v: Vec[S32] = Vec::from(&[1_s32, 2_s32])
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_receiver_written_is_unchanged, R"(
  fun g() -> Void {
    let v = Vec[S32]::from(&[1_s32, 2_s32])
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_arguments_pick_the_block, R"(
  cls A[T] { }
  sup A[S32] { !public fun make(x: S32) -> A[S32] { ret A[S32]() } }
  sup A[Bool] { !public fun make(x: Bool) -> A[Bool] { ret A[Bool]() } }
  fun g() -> Void {
    let a: A[Bool] = A::make(true)
    let b: A[S32] = A::make(1_s32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_method_generics_inferred_beside_the_receiver, R"(
  cls Box[T] { !public v: T }
  sup [T] Box[T] { !public fun pair[U](v: T, u: U) -> (Box[T], U) { ret (Box(v=v), u) } }
  fun g() -> Void {
    let (b, u) = Box::pair(1_s32, true)
    let x: Box[S32] = b
    let y: Bool = u
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_receiver_inferred_beside_a_closure_argument, R"(
  cls Box[T] { !public v: T }
  sup [T] Box[T] { !public fun mapped[F: FunRef[(T,), T]](v: T, f: F) -> Box[T] { ret Box(v=f(v)) } }
  fun g() -> Void {
    let b: Box[S32] = Box::mapped(1_s32, |x: S32| x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_ambiguous_over_two_blocks,
  SppStaticCallReceiverAmbiguousError, R"(
  cls A[T] { }
  sup A[S32] { !public fun make(x: S32) -> A[S32] { ret A[S32]() } }
  sup A[Bool] { !public fun make(x: S32) -> A[Bool] { ret A[Bool]() } }
  fun g() -> Void {
    let a = A::make(1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_not_inferred_without_arguments,
  SppGenericParameterNotInferredError, R"(
  fun g() -> Void {
    let v = Vec::new()
  }
)");

// The block's constraints filter it: "Vec::from" is in "sup [T: Clone] Vec[T]", which no argument here meets.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_not_inferred_where_the_constraints_fail,
  SppGenericParameterNotInferredError, R"(
  cls H { }
  fun g() -> Void {
    let a = [H(), H()]
    let v = Vec::from(&a)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_of_a_method_value_not_inferred,
  SppGenericParameterNotInferredError, R"(
  fun g() -> Void {
    let f = Vec::from
  }
)");

// Inside a generic body the receiver may name the body's own generic ("Vec[U]"): only the block's are to be solved.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_receiver_inferred_inside_a_generic_body, R"(
  fun f[U: Copy](x: U) -> Void {
    let v = Vec::from(&[x])
  }

  fun g() -> Void {
    f(1_s32)
  }
)");

// "self" given as an argument ("W::get(&w)") infers the receiver as a method call's receiver does: by the block's
// pattern ("ReceiverGns"), whatever its convention, and beside any other argument.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_receiver_inferred_from_the_self_argument, R"(
  cls W[T] { !public v: T }
  sup [T] W[T] {
    !public fun get(&self) -> S32 { ret 4_s32 }
    !public fun get_mut(&mut self) -> S32 { ret 6_s32 }
    !public fun take(self) -> S32 { ret 5_s32 }
    !public fun peek(&self, x: T) -> S32 { ret 7_s32 }
  }

  fun g() -> S32 {
    let mut w = W[S32](v=9_s32)
    let a = W::get(&w)
    let b = W::get_mut(&mut w)
    let c = W::peek(&w, 3_s32)
    ret a + b + c + W::take(w)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_not_inferred_from_a_self_argument_of_another_type,
  SppGenericParameterNotInferredError, R"(
  cls W[T] { !public v: T }
  sup [T] W[T] {
    !public fun get(&self) -> S32 { ret 4_s32 }
  }

  fun g() -> S32 {
    let x = 3_s32
    ret W::get(&x)
  }
)");

// An argument that cannot match its parameter's shape ("Res[...]" for
// "Key[A]") rules the only block out: that mismatch is the error, as it is
// with the receiver written, not "A" left uninferred.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_argument_not_its_parameters_shape,
  SppTypeMismatchError, R"(
  cls Key[A] { }
  sup [A] Key[A] { !public fun make() -> Res[Self, Bool] { ret Pass(Self()) } }
  cls Aead[A] { k: Key[A] }
  sup [A] Aead[A] { !public fun new(k: Key[A]) -> Self { ret Self(k=k) } }

  fun g() -> Void {
    let a = Aead::new(Key[S32]::make())
  }
)");

// A concrete parameter given another type rules the only block out the same
// way.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_argument_not_its_concrete_parameter,
  SppTypeMismatchError, R"(
  cls Box[T] { v: T }
  sup [T] Box[T] { !public fun build(v: T, n: S32) -> Self { ret Self(v=v) } }

  fun g() -> Void {
    let b = Box::build(1_u8, true)
  }
)");

// "None" matches "Opt[T]" (a member of the variant) but says nothing of "T":
// no argument is mismatched, so "T" is what is reported.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_StaticCall,
  test_invalid_receiver_not_inferred_from_a_variant_member_naming_nothing,
  SppGenericParameterNotInferredError, R"(
  cls Box[T] { v: Opt[T] }
  sup [T] Box[T] { !public fun make(v: Opt[T]) -> Self { ret Self(v=v) } }

  fun g() -> Void {
    let b = Box::make(None)
  }
)");

// A closure matches a "FunRef" parameter through its superimposition, so it
// infers the receiver rather than being reported as a mismatch.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_StaticCall,
  test_valid_receiver_inferred_through_a_closure_argument, R"(
  cls Box[T] { v: T }
  sup [T] Box[T] { !public fun from_fn(f: FunRef[(), T]) -> Self { ret Self(v=f()) } }

  fun g() -> Void {
    let b = Box::from_fn(|| 1_s32)
  }
)");

// Binding "U" makes the first "Vec[Box[U16]]" partway through "g", in a context
// of its own. The rest of "g" is still analysed as the body of "g": a "ret" and
// a "gen" are held to its type.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_InstanceMadeInBody,
  test_invalid_ret_after_it,
  SppTypeMismatchError, R"(
  cls Box[T] { !public v: T }
  fun f[T, U = Vec[Box[T]]](a: T) -> U { ret U() }

  fun g() -> Str {
    let x = f(123_u16)
    ret true
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_InstanceMadeInBody,
  test_invalid_ret_of_a_value_from_void_after_it,
  SppTypeMismatchError, R"(
  cls Box[T] { !public v: T }
  fun f[T, U = Vec[Box[T]]](a: T) -> U { ret U() }

  fun g() -> Void {
    let x = f(123_u16)
    ret true
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericInference_InstanceMadeInBody,
  test_invalid_gen_after_it,
  SppYieldedTypeMismatchError, R"(
  cls Box[T] { !public v: T }
  fun f[T, U = Vec[Box[T]]](a: T) -> U { ret U() }

  cor g() -> Gen[Str] {
    let x = f(123_u16)
    gen true
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericInference_InstanceMadeInBody,
  test_valid_ret_after_it, R"(
  cls Box[T] { !public v: T }
  fun f[T, U = Vec[Box[T]]](a: T) -> U { ret U() }

  fun g() -> Opt[S32] {
    let x = f(123_u16)
    ret None
  }
)");
