#include "test_macros.hpp"

import spp.analyse.utils.annotation_utils;

/// A method should be able to be declared as a "virtual
/// method". Apply it to a method on a superimposition block
/// and expect no errors.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinVirtualMethod,
  test_valid_usage_on_method, R"(
  cls A { }
  sup A {
    !virtual_method
    fun f() -> Void { }
  }
)");

/// A free function should not be able to be declared as a
/// virtual method. Apply it to a free function and expect
/// an annotation error to be raised.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinVirtualMethod,
  test_invalid_usage_on_function,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  !virtual_method
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinAbstractMethod,
  test_valid_usage_on_method, R"(
  cls A { }
  sup A {
    !abstract_method
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinAbstractMethod,
  test_invalid_usage_on_function,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  !abstract_method
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPublic,
  test_valid_usage_on_method, R"(
  cls A { }

  sup A {
    !public
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPublic,
  test_valid_usage_on_function, R"(
  !public
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPublic,
  test_valid_usage_on_class, R"(
  !public
  cls A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinPublic,
  test_invalid_usage_on_ext_method,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !virtual_method
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    !public
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPackage,
  test_valid_usage_on_method, R"(
  cls A { }

  sup A {
    !package
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPackage,
  test_valid_usage_on_function, R"(
  !package
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPackage,
  test_valid_usage_on_class, R"(
  !package
  cls A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinPackage,
  test_invalid_usage_on_ext_method,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !virtual_method
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    !package
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinProtected,
  test_valid_usage_on_method, R"(
  cls A { }

  sup A {
    !protected
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinProtected,
  test_valid_usage_on_function, R"(
  !protected
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinProtected,
  test_valid_usage_on_class, R"(
  !protected
  cls A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinProtected,
  test_invalid_usage_on_ext_method,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !virtual_method
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    !protected
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPrivate,
  test_valid_usage_on_method, R"(
  cls A { }

  sup A {
    !private
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPrivate,
  test_valid_usage_on_function, R"(
  !private
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPrivate,
  test_valid_usage_on_class, R"(
  !private
  cls A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinPrivate,
  test_invalid_usage_on_ext_method,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !virtual_method
    fun f(&self) -> Void { }
  }

  cls B { }
  sup B ext A {
    !private
    fun f(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinHot,
  test_valid_usage_on_method, R"(
  use std::llvm::hot
  cls A { }

  sup A {
    !hot
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinHot,
  test_valid_usage_on_ext_method, R"(
  use std::llvm::hot
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    fun f() -> Void { }
  }

  sup B ext A {
    !hot
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinHot,
  test_valid_usage_on_function, R"(
  use std::llvm::hot

  !hot
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinCold,
  test_valid_usage_on_method, R"(
  use std::llvm::cold
  cls A { }

  sup A {
    !cold
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinCold,
  test_valid_usage_on_ext_method, R"(
  use std::llvm::cold
  cls A { }
  cls B { }

  sup A {
    !virtual_method
    fun f() -> Void { }
  }

  sup B ext A {
    !cold
    fun f() -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinCold,
  test_valid_usage_on_function, R"(
  use std::llvm::cold

  !cold
  fun f() -> Void { }
)");

/// The compiler binds behaviour to an llvm annotation by
/// comparing its fully qualified name to a spelling of its own.
/// A spelling std does not define is never matched, and the
/// annotation is accepted and then silently ignored, so every
/// name the compiler checks for must resolve to a std
/// annotation. Taken from the compiler's table rather than
/// spelled again here, so a drift between the two is caught.
TEST(AnnotationAst_BuiltinLlvm, test_compiler_names_resolve_in_std) {
  for (auto const &[fq_name, _] : spp::analyse::utils::annotation_utils::kBuiltinAnnotationNames) {
    if (not fq_name.starts_with("std::llvm::")) { continue; }
    const auto fq = spp::Str(fq_name);
    const auto name = fq.substr(fq.rfind("::") + 2);
    EXPECT_NO_THROW(build_temp_project("use " + fq + "\n!" + name + "\nfun f() -> Void { }\n")) << fq;
  }
}

//

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_Custom,
  test_invalid_identifier,
  SppAnnotationTargetNotAnAnnotationError, R"(
  cls A { }

  fun invalid() -> Void { }

  !invalid
  fun f() -> A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_Custom,
  test_invalid_target_non_cmp,
  SppAnnotationTargetNotACmpFunctionError, R"(
  cls A { }

  !std::annotations::annotation
  fun aaa() -> A { }

  !aaa
  fun f() -> A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_Custom,
  test_invalid_target_not_an_annotation,
  SppAnnotationTargetNotAnAnnotationError, R"(
  cls A { }

  cmp fun aaa() -> A { }

  !aaa
  fun f() -> A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_Custom,
  test_invalid_missing_args,
  SppFunctionCallNoValidSignaturesError, R"(
  cls A { }

  !annotation(target=Annotation::function)
  cmp fun aaa(x: &StrView) -> A { }

  !aaa
  fun f() -> A { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_Custom,
  test_invalid_extra_args,
  SppFunctionCallNoValidSignaturesError, R"(
  cls A { }

  !annotation(target=Annotation::function)
  cmp fun aaa() -> A { }

  !aaa("hello")
  fun f() -> A { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_Custom,
  test_valid_no_args, R"(
  !annotation(target=Annotation::function)
  cmp fun my_annotation() -> Void { }

  !my_annotation
  fun f() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_Custom,
  test_valid_with_args, R"(
  cls A { }

  !annotation(target=Annotation::function)
  cmp fun my_annotation(a: &StrView) -> Void { }

  !my_annotation("hello world")
  fun f() -> Void { }
)");

// SPP_TEST_SHOULD_FAIL_SEMANTIC(
//     AnnotationAst,
//     test_invalid_conflicting_access_modifiers_1,
//     SppAnnotationConflictError, R"(
//     cls A { }
//
//     !public
//     !protected
//     fun f() -> A { }
// )");
//
//
// SPP_TEST_SHOULD_FAIL_SEMANTIC(
//     AnnotationAst,
//     test_invalid_conflicting_access_modifiers_2,
//     SppAnnotationConflictError, R"(
//     cls A { }
//
//     !protected
//     !private
//     fun f() -> A { }
// )");
//
//
// SPP_TEST_SHOULD_FAIL_SEMANTIC(
//     AnnotationAst,
//     test_invalid_conflicting_access_modifiers_3,
//     SppAnnotationConflictError, R"(
//     cls A { }
//
//     !private
//     !public
//     fun f() -> A { }
// )");
//
//
// SPP_TEST_SHOULD_FAIL_SEMANTIC(
//     AnnotationAst,
//     test_invalid_conflicting_temperature_1,
//     SppAnnotationConflictError, R"(
//     cls A { }
//
//     !cold
//     !hot
//     fun f() -> A { }
// )");
//
//
// SPP_TEST_SHOULD_FAIL_SEMANTIC(
//     AnnotationAst,
//     test_invalid_conflicting_temperature_2,
//     SppAnnotationConflictError, R"(
//     cls A { }
//
//     !hot
//     !cold
//     fun f() -> A { }
// )");
//
//
// SPP_TEST_SHOULD_FAIL_SEMANTIC(
//     AnnotationAst,
//     test_invalid_conflicting_function_modifier_1,
//     SppAnnotationConflictError, R"(
//     cls A { }
//     sup A {
//         !virtual_method
//         !abstract_method
//         fun f() -> A { }
//     }
// )");
//
//
// SPP_TEST_SHOULD_FAIL_SEMANTIC(
//     AnnotationAst,
//     test_invalid_conflicting_function_modifier_2,
//     SppAnnotationConflictError, R"(
//     cls A { }
//     sup A {
//         !abstract_method
//         !virtual_method
//         fun f() -> A { }
//     }
// )");

// A marker annotation applies to a class, not to an alias of one.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinZeroType,
  test_invalid_zero_type_on_type_alias,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls Plain { }

  sup Plain ext Copy { }

  !zero_type
  type Marker = Plain
)");

// Nor to one of a class's attributes.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinZeroType,
  test_invalid_zero_type_on_attribute,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A {
    !zero_type
    a: S32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinVirtualMethod,
  test_invalid_usage_on_attribute,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A {
    !virtual_method
    a: S32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinPublic,
  test_valid_usage_on_attribute, R"(
  cls A {
    !public a: S32
    !package b: S32
    !protected c: S32
    !private d: S32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinCfg,
  test_valid_usage_on_attribute, R"(
  cls A {
    !cfg(pointer_width="64|32")
    a: S32
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinCfg,
  test_valid_usage_on_use_statement, R"(
  !cfg(pointer_width="64|32")
  use std::time::duration::Duration

  fun f(d: Duration) -> Void { }
)");

// A marker on an alias leaves the aliased class unmarked, so
// constructing it is fine, and the misplaced marker is reported.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinZeroType,
  test_invalid_zero_type_on_type_alias_before_its_effect,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls Plain { }

  sup Plain ext Copy { }

  !zero_type
  type Marker = Plain

  fun f() -> Void {
    let p = Plain()
  }
)");

// "!extends" writes an empty "sup" block for each type it gives, so a class
// marked "Copy" by it is copied, not moved.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_valid_extends_copy, R"(
  !extends[Copy]()
  cls Point { !public x: S32 }

  fun f() -> Void {
    let p = Point(x=1)
    let a = p
    let b = p
  }
)");

// A generic class's block is over the class applied to its own parameters.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_valid_extends_copy_generic, R"(
  !extends[Copy]()
  cls Point[T] { !public x: T }

  fun f() -> Void {
    let p = Point(x=1)
    let a = p
    let b = p
  }
)");

// The class's parameters keep their constraints, and lose their defaults; a
// "cmp" parameter is passed on as one.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_valid_extends_copy_constrained_comp_and_default_params, R"(
  !extends[Copy]()
  cls Buf[T: Copy, cmp n: USize, U = S32] { !public x: T }

  fun f() -> Void {
    let p = Buf[S32, 2_uz](x=1)
    let a = p
    let b = p
  }
)");

// A variadic class's block passes its pack on.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_valid_extends_copy_variadic, R"(
  !extends[Copy]()
  cls Pack[..Ts] { }

  fun f() -> Void {
    let p = Pack[S32, Bool]()
    let a = p
    let b = p
  }
)");

// Several types give a block each; a user marker is one like any other.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_valid_extends_several, R"(
  cls Marker { }

  !extends[Copy, Marker]()
  cls Point { !public x: S32 }

  fun g[T: Marker](t: T) -> Void { }

  fun f() -> Void {
    let p = Point(x=1)
    g(p)
    g(p)
  }
)");

// The annotation is found by its qualified name too.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_valid_extends_qualified, R"(
  !std::annotations::extends[Copy]()
  cls Point { !public x: S32 }

  fun f() -> Void {
    let p = Point(x=1)
    let a = p
    let b = p
  }
)");

// The block is checked as a written one is: "Copy" needs copyable attributes.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_invalid_extends_copy_non_copyable_attribute,
  SppGenericConstraintError, R"(
  !extends[Copy]()
  cls Point { !public x: Str }
)");

// An "!extends" and a written block of the same type extend the class twice.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_invalid_extends_and_written_block,
  SppSuperimpositionDoubleExtensionError, R"(
  !extends[Copy]()
  cls Point { !public x: S32 }

  sup Point ext Copy { }
)");

// The same type twice in one "!extends" extends the class twice.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_invalid_extends_same_type_twice,
  SppSuperimpositionDoubleExtensionError, R"(
  !extends[Copy, Copy]()
  cls Point { !public x: S32 }
)");

// An unknown type is reported where the annotation names it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_invalid_extends_unknown_type,
  SppIdentifierUnknownError, R"(
  !extends[Nope]()
  cls Point { !public x: S32 }
)");

// Only a type is superimposed: a "cmp" argument is rejected by the
// annotation's own signature.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_invalid_extends_comp_argument,
  SppFunctionCallNoValidSignaturesError, R"(
  !extends[1]()
  cls Point { !public x: S32 }
)");

// "!extends" applies to a class only.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinExtends,
  test_invalid_extends_on_function,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  !extends[Copy]()
  fun g() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinPublic,
  test_invalid_usage_on_ext_cmp,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !public cmp n: U32 = 1_u32
  }

  cls B { }
  sup B ext A {
    !public cmp n: U32 = 2_u32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinPublic,
  test_invalid_usage_on_ext_type,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !public type T = U32
  }

  cls B { }
  sup B ext A {
    !public type T = U32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinPrivate,
  test_invalid_usage_on_ext_cmp,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !public cmp n: U32 = 1_u32
  }

  cls B { }
  sup B ext A {
    !private cmp n: U32 = 2_u32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_BuiltinPrivate,
  test_invalid_usage_on_ext_type,
  SppCalledAnnotationAppliedToInvalidAstError, R"(
  cls A { }
  sup A {
    !public type T = U32
  }

  cls B { }
  sup B ext A {
    !private type T = U32
  }
)");

// An annotation of one's own named "extends" is not std's, so "P" is not "Copy", by its path or its bare name.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_Custom,
  test_invalid_own_extends_is_not_the_builtin,
  SppUninitializedMemoryUseError, R"(
  !annotation(target=Annotation::class)
  cmp fun extends[T]() -> Void { }

  !main::extends[std::copy::Copy]()
  cls P { !public x: U32 }

  fun f() -> Void {
    let p = P(x=1_u32)
    let q = p
    let r = p
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  AnnotationAst_Custom,
  test_invalid_own_extends_is_not_the_builtin_bare,
  SppUninitializedMemoryUseError, R"(
  !annotation(target=Annotation::class)
  cmp fun extends[T]() -> Void { }

  !extends[std::copy::Copy]()
  cls P { !public x: U32 }

  fun f() -> Void {
    let p = P(x=1_u32)
    let q = p
    let r = p
  }
)");
