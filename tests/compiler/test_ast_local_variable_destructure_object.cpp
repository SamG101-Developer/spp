#include "test_macros.hpp"

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_multiple_multi_skip,
  SppMultipleRestPatternsError, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let Point(x, .., ..) = Point(x=1, y=2)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_array_missing_attribute,
  SppArgumentMissingError, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let Point(x) = Point(x=1, y=2)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_array_invalid_attribute,
  SppIdentifierUnknownError, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let Point(x, y, z) = Point(x=1, y=2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_simple, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let Point(x, mut y) = Point(x=1, y=2)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_with_multi_skip, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
  }

  fun f() -> Void {
    let Point(x, .., mut z) = Point(x=1, y=2, z=3)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_with_bound_multi_skip,
  SppVariableObjectDestructureWithBoundRestPatternError, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
  }

  fun f() -> Void {
    let Point(x, ..y, z) = Point(x=1, y=2, z=3)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_nested_array, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
    !public dir: [S32; 3_uz]
  }

  fun f() -> Void {
    let Point(.., dir=[xd, yd, mut zd]) = Point(x=1, y=2, z=3, dir=[1, 2, 3])
    zd = 4
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_nested_tuple, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
    !public dir: (S32, S32, S32)
  }

  fun f() -> Void {
    let Point(.., dir=(xd, yd, mut zd)) = Point(x=1, y=2, z=3, dir=(1, 2, 3))
    zd = 4
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_nested_object, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  cls Line {
    !public start: Point
    !public end: Point
  }

  fun f() -> Void {
    let line = Line(start=Point(x=1, y=2), end=Point(x=3, y=4))
    let Line(start=Point(mut x as sx, mut y as sy), end=Point(mut x as ex, mut y as ey)) = line
    sx = 10
    sy = 20
    ex = 30
    ey = 40
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_assign_to_uninitialized_parts, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let Point(mut x, mut y): Point
    x = 1
    y = 2
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_explicit_type_missing_attribute,
  SppArgumentMissingError, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
  }

  fun f() -> Void {
    let Point(x): Point
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_explicit_type_too_small,
  SppIdentifierUnknownError, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let Point(x, y, z): Point
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_assign_to_individual_part_wrong_type,
  SppTypeMismatchError, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
  }

  fun f() -> Void {
    let Point(mut x, y, z): Point
    x = true
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_target_with_convention_ref,
  SppTypeMismatchError, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
  }

  fun f(p: &Point) -> Void {
    let Point(mut x, y, z) = p
    x = 10
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_target_with_convention_mut,
  SppTypeMismatchError, R"(
  cls Point {
    !public x: S32
    !public y: S32
    !public z: S32
  }

  fun f(p: &mut Point) -> Void {
    let Point(mut x, y, z) = p
    x = 10
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst_MaterializeRhs,
  test_valid_scoped_value_case, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(a: S32) -> Void {
    let Point(x, y) = case a == 1 { Point(x=0, y=9) } else { Point(x=1, y=8) }
    let done = false
    loop done { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst_MaterializeRhs,
  test_valid_scoped_value_case_chain, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f(a: S32) -> Void {
    let Point(x, y) = case a == 1 { Point(x=0, y=9) }
    else case a == 2 { Point(x=1, y=8) }
    else case a == 3 { Point(x=2, y=7) }
    else { Point(x=3, y=6) }
    let done = false
    loop done { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst_MaterializeRhs,
  test_valid_scoped_value_inner_scope, R"(
  cls Point {
    !public x: S32
    !public y: S32
  }

  fun f() -> Void {
    let Point(x, y) = {
      let a = 1
      Point(x=a, y=9)
    }
    let done = false
    loop done { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst_MaterializeRhs,
  test_valid_scoped_value_moved_once, R"(
  cls Pair {
    !public a: Str
    !public b: Str
  }

  fun f(c: Bool) -> Void {
    let s = Str::from("a")
    let Pair(a, b) = case c { Pair(a=s, b=Str::from("b")) } else { Pair(a=s, b=Str::from("d")) }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst_MaterializeRhs,
  test_invalid_scoped_value_already_moved,
  SppUninitializedMemoryUseError, R"(
  cls Pair {
    !public a: Str
    !public b: Str
  }

  fun f(c: Bool) -> Void {
    let s = Str::from("a")
    let t = s
    let Pair(a, b) = case c { Pair(a=s, b=Str::from("b")) } else { Pair(a=s, b=Str::from("d")) }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst_MaterializeRhs,
  test_valid_function_call_value, R"(
  cls Pair {
    !public a: Str
    !public b: Str
  }

  fun g() -> Pair {
    ret Pair(a=Str::from("a"), b=Str::from("b"))
  }

  fun f() -> Void {
    let Pair(a, b) = g()
    let done = false
    loop done { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst_MaterializeRhs,
  test_invalid_place_value_used_after_partial_move,
  SppUninitializedMemoryUseError, R"(
  cls Pair {
    !public a: Str
    !public b: Str
  }

  fun f() -> Void {
    let p = Pair(a=Str::from("a"), b=Str::from("b"))
    let Pair(a, b) = p
    let q = p
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_destructure_of_a_generic_class_in_its_sup, R"(
  !public cls Box[T] { !public v: T }
  sup [T: std::copy::Copy] Box[T] ext std::copy::Copy { }
  sup [T: std::copy::Copy] Box[T] {
    !public fun get(self) -> T {
      let Box[T](v) = self
      ret v
    }
  }
  fun f() -> Void {
    let a: S32 = Box(v=1).get()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_destructure_of_self_in_its_generic_sup, R"(
  !public cls Box[T] { !public v: T }
  sup [T: std::copy::Copy] Box[T] ext std::copy::Copy { }
  sup [T: std::copy::Copy] Box[T] {
    !public fun get(self) -> T {
      let Self(v) = self
      ret v
    }
  }
  fun f() -> Void {
    let a: S32 = Box(v=1).get()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_destructure_of_a_generic_class_in_its_sup_inferred, R"(
  !public cls Box[T] { !public v: T }
  sup [T: std::copy::Copy] Box[T] ext std::copy::Copy { }
  sup [T: std::copy::Copy] Box[T] {
    !public fun get(self) -> T {
      let Box(v) = self
      ret v
    }
  }
  fun f() -> Void {
    let a: S32 = Box(v=1).get()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_generic_arguments_inferred_from_the_value, R"(
  cls Box[T] { !public v: T }

  fun f() -> Void {
    let b = Box(v=1_s32)
    let Box(v) = b
    let x: S32 = v
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_invalid_binding_of_an_inferred_destructure_has_the_value_type,
  SppTypeMismatchError, R"(
  cls Box[T] { !public v: T }

  fun f() -> Void {
    let b = Box(v=1_s32)
    let Box(v) = b
    let x: Bool = v
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_comp_generic_arguments_inferred_from_the_value, R"(
  cls Parts[T, cmp k: USize, cmp m: USize] {
    !public head: Arr[T, k]
    !public tail: Arr[T, m]
  }

  fun f() -> Void {
    let p = Parts[S32, 1_uz, 2_uz](head=[1_s32], tail=[2_s32, 3_s32])
    let Parts(head, tail) = p
    let h: Arr[S32, 1_uz] = head
    let t: Arr[S32, 2_uz] = tail
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_generic_arguments_inferred_in_a_nested_destructure, R"(
  cls Box[T] { !public v: T }
  cls Outer { !public inner: Box[S32] }

  fun f() -> Void {
    let o = Outer(inner=Box(v=1_s32))
    let Outer(inner=Box(v)) = o
    let x: S32 = v
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_generic_arguments_inferred_through_an_alias, R"(
  cls Box[T] { !public v: T }
  type Bx[T] = Box[T]

  fun f() -> Void {
    let b = Box(v=1_s32)
    let Bx(v) = b
    let x: S32 = v
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_valid_generic_arguments_partly_written, R"(
  cls Two[A, B] {
    !public a: A
    !public b: B
  }

  fun f() -> Void {
    let t = Two(a=1_s32, b=false)
    let Two[S32](a, b) = t
    let y: Bool = b
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectGeneric,
  test_invalid_written_generic_argument_disagrees_with_the_value,
  SppTypeMismatchError, R"(
  cls Box[T] { !public v: T }

  fun f() -> Void {
    let b = Box(v=1_s32)
    let Box[Bool](v) = b
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_inherited_attribute_left_out,
  SppArgumentMissingError, R"(
  cls B { !public b: S32 }
  cls D { !public own: S32 }
  sup D ext B { }
  fun f2() -> Void {
    let d = D(own=1_s32, b=2_s32)
    let D(own) = d
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_inherited_attribute_left_out_by_rest, R"(
  cls B { !public b: S32 }
  cls D { !public own: S32 }
  sup D ext B { }
  fun f2() -> Void {
    let d = D(own=1_s32, b=2_s32)
    let D(own, ..) = d
    let r = own
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_inherited_attribute_named, R"(
  cls B { !public b: S32 }
  cls D { !public own: S32 }
  sup D ext B { }
  fun f2() -> Void {
    let d = D(own=1_s32, b=2_s32)
    let D(own, b) = d
    let r = own * 10_s32 + b
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_parameter_leaving_out_an_inherited_attribute,
  SppArgumentMissingError, R"(
  cls B { !public b: S32 }
  cls D { !public own: S32 }
  sup D ext B { }
  fun f(D(own): D) -> S32 { ret own }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_generic_inherited_attribute_left_out,
  SppArgumentMissingError, R"(
  cls GB[T] { !public g: T }
  cls GD[T] { !public own: T }
  sup [T] GD[T] ext GB[T] { }
  fun f2() -> Void {
    let GD(own) = GD[S32](own=1_s32, g=2_s32)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_generic_inherited_attribute_named, R"(
  cls GB[T] { !public g: T }
  cls GD[T] { !public own: T }
  sup [T] GD[T] ext GB[T] { }
  fun f2() -> Void {
    let GD(own, g) = GD[S32](own=1_s32, g=2_s32)
    let r = own * 10_s32 + g
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_alias_leaving_out_an_inherited_attribute,
  SppArgumentMissingError, R"(
  cls B { !public b: S32 }
  cls D { !public own: S32 }
  sup D ext B { }
  type DA = D
  fun f2() -> Void {
    let d = D(own=1_s32, b=2_s32)
    let DA(own) = d
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_self_leaving_out_an_inherited_attribute,
  SppArgumentMissingError, R"(
  cls B { !public b: S32 }
  cls D { !public own: S32 }
  sup D ext B { }
  sup D { !public fun t(self) -> S32 { let Self(own) = self
   ret own } }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_valid_attributes_of_one_name_left_out_by_rest, R"(
  cls B { !public b: S32 }
  cls B2 { !public b: S32 }
  cls Two { }
  sup Two ext B { }
  sup Two ext B2 { }
  fun f2() -> Void {
    let Two(..) = Two()
    let r = 7_s32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_attribute_two_bases_declare,
  SppAmbiguousMemberAccessError, R"(
  cls B { !public b: S32 }
  cls B2 { !public b: S32 }
  cls Two { }
  sup Two ext B { }
  sup Two ext B2 { }
  fun f2() -> Void {
    let Two(b) = Two()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_attribute_named_twice,
  SppIdentifierDuplicateError, R"(
  cls Q { !public x: S32 }
  fun f2() -> Void {
    let Q(x as a, x as b) = Q(x=1_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_attribute_named_twice_with_a_rest,
  SppIdentifierDuplicateError, R"(
  cls B { !public b: S32 }
  cls D { !public own: S32 }
  sup D ext B { }
  fun f2() -> Void {
    let D(own as a, own as b, ..) = D(own=1_s32, b=2_s32)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_parameter_naming_an_attribute_twice,
  SppIdentifierDuplicateError, R"(
  cls Q { !public x: S32 }
  fun f(Q(x as a, x as b): Q) -> S32 { ret a }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  LocalVariableDestructureObjectAst,
  test_invalid_closure_naming_an_attribute_twice,
  SppIdentifierDuplicateError, R"(
  cls Q { !public x: S32 }
  fun f2() -> Void {
    let c = |Q(x as a, x as b): Q| a
  }
)");
