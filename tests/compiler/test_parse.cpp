#include "test_macros_parse.hpp"
import spp.analyse.errors.semantic_error;
import spp.asts._all;

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_intentional_error, R"(
  3254gGG
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseClassPrototype, R"(
  cls MyClass { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseClassAttribute, R"(
  cls MyClass {
    my_attr_1: S32
    my_attr_2: S32
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseSupPrototypeExtension, R"(
  sup MyClass ext Copy { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseSupPrototypeFunctions, R"(
  sup MyClass { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseSupTypeStatement, R"(
  sup MyClass {
    type NewType = OldType
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseSubroutinePrototype, R"(
  fun my_function() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseCoroutinePrototype, R"(
  cor my_coroutine() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseFunctionCallArgumentKeyword, R"(
  fun my_function() -> Void {
    other_function(arg1=other_thing, arg2=2)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseFunctionCallArgumentPositional, R"(
  fun my_function() -> Void {
    other_function(1, 2)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_call_no_arguments, R"(
  fun my_function() -> Void {
    other_function()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_call_arguments, R"(
  fun my_function() -> Void {
    other_function(1, arg=false)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_self_parameter_mov, R"(
  sup MyClass {
    fun my_method(self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_self_parameter_mut_mov, R"(
  sup MyClass {
    fun my_method(mut self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_self_parameter_mut, R"(
  sup MyClass {
    fun my_method(&mut self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_self_parameter_ref, R"(
  sup MyClass {
    fun my_method(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_required_parameters, R"(
  fun my_function(arg1: S32, arg2: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_optional_parameters, R"(
  fun my_function(arg2: S32 = 0) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_variadic_parameters, R"(
  fun my_function(arg1: S32, ..arg2: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_function_parameters, R"(
  fun my_function(arg1: S32, arg2: S32 = 0, ..arg3: S32) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_generic_argument_type_named, R"(
  fun my_function() -> Void {
    other_function[T=S32, U=Str]()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_generic_argument_type_unnamed, R"(
  fun my_function() -> Void {
    other_function[S32, Str]()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_generic_argument_comp_named, R"(
  fun my_function() -> Void {
    other_function[n=1, m=2]()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_generic_argument_comp_unnamed, R"(
  fun my_function() -> Void {
    other_function[1, 2]()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_generic_arguments, R"(
  fun my_function() -> Void {
    other_function[S32, Str, T=Bool, n=1]()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterTypeRequired, R"(
  fun my_function[T, U]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterTypeOptional, R"(
  fun my_function[T=S32, U=Str]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterTypeVariadic, R"(
  fun my_function[T, ..U]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterType, R"(
  fun my_function[T, U=S32, ..V]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterCompRequired, R"(
  fun my_function[cmp n: S32, cmp m: S32]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterCompOptional, R"(
  fun my_function[cmp n: S32=1, cmp m: S32=2]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterCompVariadic, R"(
  fun my_function[cmp ..m: S32]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterCompRequiredConstrained, R"(
  fun my_function[cmp n: S32 and n > 0, cmp m: S32 and m > n and m < 64]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterCompOptionalConstrained, R"(
  cls Ring[T, cmp cap: USize and cap > 0_uz = 16_uz] { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterCompVariadicConstrained, R"(
  fun my_function[cmp ..ws: U32 and ws > 0_u32]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseGenericParameterCompConstraintMissing, R"(
  fun my_function[cmp n: S32 and]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseGenericParameterCompConstraintTrailingAnd, R"(
  fun my_function[cmp n: S32 and n > 0 and]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGenericParameterComp, R"(
  fun my_function[cmp n: S32, cmp m: S32=1, cmp ..o: S32]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseGenericParameterGroupEmptyClass, R"(
  cls MyClass[] { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseGenericParameterGroupEmptyFunction, R"(
  fun my_function[]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseGenericArgumentGroupEmptyCall, R"(
  fun my_function() -> Void { other[]() }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseGenericArgumentGroupEmptyType, R"(
  fun my_function() -> Void { let x: Vec[] = Vec() }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_generic_parameters, R"(
  fun my_function[cmp n: S32, T, cmp m: S32=1, U=Str, cmp ..o: S32, ..V]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_generic_inline_constraints, R"(
  fun my_function[T: Copy, U: Clone and Copy]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_annotations_function, R"(
  !annotation1
  fun my_function() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_annotations_class, R"(
  !annotation1
  cls MyClass { }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_a, R"(
  fun my_function() -> Void {
    variable |= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_b, R"(
  fun my_function() -> Void {
    variable ^= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_c, R"(
  fun my_function() -> Void {
    variable &= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_d, R"(
  fun my_function() -> Void {
    variable += other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_e, R"(
  fun my_function() -> Void {
    variable -= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_f, R"(
  fun my_function() -> Void {
    variable *= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_g, R"(
  fun my_function() -> Void {
    variable /= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_h, R"(
  fun my_function() -> Void {
    variable %= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_0_i, R"(
  fun my_function() -> Void {
    variable **= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_1, R"(
  fun my_function() -> Void {
    variable or other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_2, R"(
  fun my_function() -> Void {
    variable and another_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_3, R"(
  fun my_function() -> Void {
    variable is Destructure(a=1, b, ..)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_4_a, R"(
  fun my_function() -> Void {
    variable == other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_4_b, R"(
  fun my_function() -> Void {
    variable != other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_4_c, R"(
  fun my_function() -> Void {
    variable < other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_4_d, R"(
  fun my_function() -> Void {
    variable <= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_4_e, R"(
  fun my_function() -> Void {
    variable > other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_4_f, R"(
  fun my_function() -> Void {
    variable >= other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_5, R"(
  fun my_function() -> Void {
    variable | other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_6, R"(
  fun my_function() -> Void {
    variable ^ other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_7, R"(
  fun my_function() -> Void {
    variable & other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_8_a, R"(
  fun my_function() -> Void {
    variable << other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_8_b, R"(
  fun my_function() -> Void {
    variable >> other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_9_a, R"(
  fun my_function() -> Void {
    variable + other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_9_b, R"(
  fun my_function() -> Void {
    variable - other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_10_a, R"(
  fun my_function() -> Void {
    variable * other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_10_b, R"(
  fun my_function() -> Void {
    variable / other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_10_c, R"(
  fun my_function() -> Void {
    variable % other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_binary_expression_precedence_10_d, R"(
  fun my_function() -> Void {
    variable ** other_variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_unary_expression_async_op, R"(
  fun my_function() -> Void {
    async function()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_unary_expression_bit_not_op, R"(
  fun my_function() -> Void {
    ~variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_unary_expression_bit_not_op_nested, R"(
  fun my_function() -> Void {
    ~~variable & ~other_variable.field
  }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_unary_expression_bit_not_op_postfix, R"(
  fun my_function() -> Void {
    variable~
  }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_unary_expression_bit_not_op_no_operand, R"(
  fun my_function() -> Void {
    let x = ~
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_unary_expression_deref_op, R"(
  fun my_function() -> Void {
    borrow@
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_function_call, R"(
  fun my_function() -> Void {
    function()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_member_access_runtime, R"(
  fun my_function() -> Void {
    variable.field
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_member_access_runtime_numeric, R"(
  fun my_function() -> Void {
    tuple.0
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_member_access_static, R"(
  fun my_function() -> Void {
    Type::method()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_early_return, R"(
  fun my_function() -> Void {
    function()?
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_not_keyword, R"(
  fun my_function() -> Void {
    variable.not
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_res_keyword, R"(
  fun my_function() -> Void {
    generator.res()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_index, R"(
  fun my_function() -> Void {
    vec[0_uz]
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_postfix_expression_slice, R"(
  fun my_function() -> Void {
    generator[0_uz to 1_uz]
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_parenthesized_expression, R"(
  fun my_function() -> Void {
    (variable)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseSelfIdentifier, R"(
  fun my_function() -> Void {
    self
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_right_fold_expression, R"(
  fun my_function() -> Void {
    tuple + ..
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_left_fold_expression, R"(
  fun my_function() -> Void {
    .. + tuple
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_expression_patterns, R"(
  fun my_function() -> Void {
    case my_tuple of {
      is (1, 2, a) { }
      is (3, b, 4) { }
      is (c, 5, 6) { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_expression_patterns_simple, R"(
  fun my_function() -> Void {
    case my_tuple == (1, 2, 3) {
    }
    else case some_other_expression {
    }
    else {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_loop_expression_boolean_condition, R"(
  fun my_function() -> Void {
    loop true {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_loop_expression_iterable_condition, R"(
  fun my_function() -> Void {
    loop i in some_vector {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_loop_expression_else_block, R"(
  fun my_function() -> Void {
    loop i in some_vector {
    }
    else {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_gen_no_expression, R"(
  fun my_function() -> Void {
    gen
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_gen_mov_expression, R"(
  fun my_function() -> Void {
    gen variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_gen_ref_expression, R"(
  fun my_function() -> Void {
    gen &variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_gen_mut_expression, R"(
  fun my_function() -> Void {
    gen &mut variable
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_gen_expression_unroll, R"(
  fun my_function() -> Void {
    gen with another_generator
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_ret_statement_no_value, R"(
  fun my_function() -> Void {
    ret
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_ret_statement_value, R"(
  fun my_function() -> Void {
    ret 1
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_exit_statement_no_value, R"(
  fun my_function() -> Void {
    loop true {
      loop true {
        exit exit
      }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_exit_statement_value, R"(
  fun my_function() -> Void {
    loop true {
      loop true {
        exit exit 1
      }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_exit_statement_skip, R"(
  fun my_function() -> Void {
    loop true {
      loop true {
        exit skip
      }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseSkipStatement, R"(
  fun my_function() -> Void {
    loop true {
      loop true {
        skip
      }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseInnerScope, R"(
  fun my_function() -> Void {
    {
      inner_function()
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGlobalTypeStatement, R"(
  type MyString = Str

)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_global_constant, R"(
  cmp constant: S32 = 1

)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_global_constant_advanced, R"(
  cmp glob_array_1: Arr[std::bignum::bigint::BigInt, 100_uz] = std::array::Arr[std::bignum::bigint::BigInt, 100_uz]()
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLetStatementInitialized, R"(
  fun my_function() -> Void {
    let a = 1
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLetStatementUninitialized, R"(
  fun my_function() -> Void {
    let a: S32
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_local_variable_destructure_with_single_skip, R"(
  fun my_function() -> Void {
    let (a, _, b, _) = tuple
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_local_variable_destructure_with_multiple_skip, R"(
  fun my_function() -> Void {
    let (a, .., b) = tuple
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_local_variable_destructure_with_single_identifier_alias, R"(
  fun my_function() -> Void {
    let MyType(attr as a) = object
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLocalVariableSingleIdentifier, R"(
  fun my_function() -> Void {
    let a = 1
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLocalVariableDestructureArray, R"(
  fun my_function() -> Void {
    let [a, b, c] = array
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLocalVariableDestructureTuple, R"(
  fun my_function() -> Void {
    let (a, b, c) = tuple
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLocalVariableDestructureObject, R"(
  fun my_function() -> Void {
    let MyType(a, b, c) = object
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_local_variable_destructure_object_attr_binding, R"(
  fun my_function() -> Void {
    let MyType(attr1=Point(x, y), attr2) = object
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseAssignmentStatement, R"(
  fun my_function() -> Void {
    variable = 1
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_assignment_multiple_statement, R"(
  fun my_function() -> Void {
    a, b, c = 1, 2, 3
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_else_pattern, R"(
  fun my_function() -> Void {
    case value {
    }
    else {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_else_case_pattern_with_condition, R"(
  fun my_function() -> Void {
    case value == 1 {
    }
    else case value == 2 {
    }
    else case value == 3 {
    }
    else {
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_destructure_array, R"(
  fun my_function() -> Void {
    case value of {
      is [a, b, c] { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_destructure_tuple, R"(
  fun my_function() -> Void {
    case value of {
      is (a, b, c) { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_destructure_object, R"(
  fun my_function() -> Void {
    case value of {
      is MyType(a, b, c) { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_destructure_object_attr_binding, R"(
  fun my_function() -> Void {
    case value of {
      is MyType(attr1=Point(x, y), attr2) { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_destructure_literal, R"(
  fun my_function() -> Void {
    case value of {
      == 1 { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_case_destructure_expression, R"(
  fun my_function() -> Void {
    case array of {
      == some_function_call { }
      == other_function_call { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParsePatternGuard, R"(
  fun my_function() -> Void {
    case value of {
      == 1 and some_condition { }
      == 2 and other_condition { }
    }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_convention_mutable_borrow, R"(
  fun my_function(a: &mut S32) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_convention_immutable_borrow, R"(
  fun my_function(a: &S32) -> Void {
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_object_initializer_argument_named, R"(
  fun my_function() -> Void {
    MyType(attr1=1, attr2=2)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_object_initializer_argument_unnamed, R"(
  fun my_function() -> Void {
    MyType(attr1, attr2)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_object_initializer_argument_default, R"(
  fun my_function() -> Void {
    MyType(1, ..other)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_object_initializer_arguments, R"(
  fun my_function() -> Void {
    MyType(attr1, attr2=other, ..other)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseTypeTuple, R"(
  fun my_function() -> Void {
    let a: (S32, S32)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseTypeArray, R"(
  fun my_function() -> Void {
    let a: [S32; 5]
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_type_variant, R"(
  fun my_function() -> Void {
    let a: S32 or Str
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_type_single, R"(
  fun my_function() -> Void {
    let a: S32
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_type_with_namespace, R"(
  fun my_function() -> Void {
    let a: std::inner::Str
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_nested_type, R"(
  fun my_function() -> Void {
    let a: std::inner::Str::ValueType::Other
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_type_with_self, R"(
  fun my_function() -> Void {
    let a: Self
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_type_with_self_nested, R"(
  fun my_function() -> Void {
    let a: Self::InnerType
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLiteralFloat, R"(
  fun my_function() -> Void {
    let a = 1.0
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLiteralInteger, R"(
  fun my_function() -> Void {
    let a = 1
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_literal_integer_with_sign, R"(
  fun my_function() -> Void {
    let a = -1
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_literal_integer_with_type, R"(
  fun my_function() -> Void {
    let a = 1_u64
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_literal_integer_base_2, R"(
  fun my_function() -> Void {
    let a = 0b101
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_literal_integer_base_16, R"(
  fun my_function() -> Void {
    let a = 0x1f
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLiteralString, R"(
  fun my_function() -> Void {
    let a = "string"
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseLiteralBoolean, R"(
  fun my_function() -> Void {
    let a = true
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_literal_tuple_0_items, R"(
  fun my_function() -> Void {
    let a = ()
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_tuple_1_item, R"(
  fun my_function() -> Void {
    let a = (1,)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_tuple_n_items, R"(
  fun my_function() -> Void {
    let a = (1, 2, 3)
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_array_0_items, R"(
  fun my_function() -> Void {
    let a = [S32, 8]
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_array_n_items, R"(
  fun my_function() -> Void {
    let a = [1,2,3]
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_main, R"(
  fun main(args: std::vector::Vec[std::string::Str]) -> std::void::Void {
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_closure_no_params, R"(
  fun my_function() -> Void {
    let my_closure = || { }
  }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_closure_variadic_parameter, R"(
  fun f() -> Void {
    let c = |..xs: S32| -> S32 { ret 7_s32 }
  }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_closure_variadic_parameter_after_others, R"(
  fun f() -> Void {
    let c = |a: Bool, ..xs: S32| { }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_closure_body_on_the_next_line, R"(
  fun f() -> Void {
    let c = |x: S32|
      x
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_closure_starting_a_line_after_an_expression, R"(
  fun f() -> Void {
    let a = 1_s32
    |x: S32| x + a
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_closure_with_params, R"(
  fun my_function() -> Void {
    let my_closure = |a: S32, b: S32| { }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_closure_with_capture, R"(
  fun my_function() -> Void {
    let my_closure = |caps a, &b, &mut c| { }
  }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  parse_closure_with_params_and_capture, R"(
  fun my_function() -> Void {
    let my_closure = |a: S32, b: S32 caps c, &d, &mut e| { }
  }
)");

// "$" names are made by the compiler (function mocks, desugaring temporaries), never parsed: written, it is no token.
SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_dollar_class_name, R"(
  cls $Foo { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_dollar_variable_name, R"(
  fun my_function() -> Void {
    let $x = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  parse_dollar_static_member, R"(
  fun my_function() -> Void {
    let f = Foo::$Bar
  }
)");

// An "and" between two types would be an intersection type, which the language does not have: it is a syntax error
// naming that, not a type the compiler cannot build.
TEST(SppParser, ParseIntersectionTypeIsNotSupported) {
  try {
    INJECT_CODE(R"(
  fun f(x: A and B) -> Void { }
)", Parse);
    ADD_FAILURE() << "Expected a syntax error";
  }
  catch (spp::parse::errors::SppSyntaxError const &e) {
    EXPECT_NE(e.Message.find("Intersection types (\"A and B\") are not supported"), spp::Str::npos) << e.Message;
  }
}

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseDynType, R"(
  fun f(a: &dyn Widget, b: &mut dyn std::Widget, c: Single[dyn Widget]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseDynIsAKeyword, R"(
  fun f() -> Void {
    let dyn = 1
  }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseDynTwice, R"(
  cls Widget { }
  fun f(w: &dyn dyn Widget) -> Void { }
)");

// A token of several characters is written together: whitespace between its parts ends it, so ": :" is two colons,
// not "::".
SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseSpacedDoubleColon, R"(
  fun f() -> Void { let a = std: :boolean::Bool() }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseSpacedArrowRight, R"(
  fun f() - > Void { }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseSpacedEquals, R"(
  fun f() -> Void { let a = 1 = = 1 }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseSpacedShlAssign, R"(
  fun f() -> Void { let mut a = 1
  a << = 1 }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseSpacedIntegerSuffix, R"(
  fun f() -> Void { let a = 1 _u8 }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseSpacedHexPrefix, R"(
  fun f() -> Void { let a = 0x 1f }
)");

SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseSpacedFloatSuffix, R"(
  fun f() -> Void { let a = 1.5 _f32 }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseGluedMultiCharacterTokens, R"(
  fun f() -> Void {
    let a = std::boolean::Bool()
    let b = 1 == 1 and 1 != 2 and 1 <= 2 and 2 >= 1
    let mut c = 1_u8
    c <<= 1_u8
    c **= 2_u8
    let d = 0x1f + 0b101 + 0o17
    let e = 1.5_f32
  }
)");

// No "F256" type exists (LLVM has no 256-bit float), so "_f256" is no suffix: the parser's suffixes are the number
// types' ("kNumberTypes").
SPP_TEST_SHOULD_FAIL_SYNTACTIC(
  ParseFloatSuffixF256, R"(
  fun f() -> Void { let a = 1.5_f256 }
)");

SPP_TEST_SHOULD_PASS_SYNTACTIC(
  ParseClosureCoroutine, R"(
  fun my_function() -> Void {
    let x = cor |a: S32| { gen a }
  }
)");
