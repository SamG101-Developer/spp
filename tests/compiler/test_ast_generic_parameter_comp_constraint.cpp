#include "test_macros.hpp"

import spp.analyse.utils.operator_desugaring;
import spp.asts._all;
import spp.asts.utils.ast_utils;
import spp.lex.lexer;
import spp.lex.tokens;
import spp.parse.parser_spp;

// A comp parameter's constraint ("cmp n: USize and n > 0_uz") is everything after the first "and", parsed as one
// expression, stopping at the "," / "=" / "]" that ends the parameter. Parsed only here: analysis is a later step of
// docs_open/cmp-generic-constraints.md.

namespace {
  auto ParseParam(spp::Str const &code) -> spp::Unique<spp::asts::GenericParameterAst> {
    auto parser = spp::parse::ParserSpp(spp::lex::Lexer(code).Lex());
    auto ast = parser.ParseGenericParameter();
    EXPECT_NE(ast, nullptr) << "\"" << code << "\" did not parse";
    return ast;
  }

  /// The constraint's top-level operator: what the whole expression is, "and" for a chain of atoms.
  auto TopOp(spp::asts::GenericParameterAst const &param) -> spp::lex::SppTokenType {
    const auto op = param.CompConstraint != nullptr
      ? spp::analyse::utils::operator_desugaring::OperationOf(*param.CompConstraint)
      : spp::Nullopt;
    EXPECT_TRUE(op.has_value()) << "the constraint is not a binary expression";
    return op.has_value() ? op->Op : spp::lex::SppTokenType::SP_NO_TOK;
  }
}

TEST(TestGenericParameterCompConstraint, test_required_without_constraint) {
  const auto param = ParseParam("cmp n: USize");
  ASSERT_NE(param, nullptr);
  EXPECT_EQ(param->CompConstraint, nullptr);
  EXPECT_EQ(param->TokAnd, nullptr);
  EXPECT_EQ(param->ToString(), "cmp n: USize");
}

TEST(TestGenericParameterCompConstraint, test_required_with_constraint) {
  const auto param = ParseParam("cmp n: USize and n > 0_uz");
  ASSERT_NE(param, nullptr);
  ASSERT_NE(param->CompConstraint, nullptr);
  ASSERT_NE(param->TokAnd, nullptr);
  EXPECT_FALSE(param->IsOptional());
  EXPECT_EQ(TopOp(*param), spp::lex::SppTokenType::TK_GT);
  EXPECT_EQ(param->ToString(), "cmp n: USize and (n > 0_uz)");
  EXPECT_EQ(param->PosEnd(), param->CompConstraint->PosEnd());
}

// The "and" is the token as written, at its place in the source, not a default.
TEST(TestGenericParameterCompConstraint, test_and_token_is_the_written_one) {
  const spp::Str code = "cmp n: USize and n > 0_uz";
  const auto param = ParseParam(code);
  ASSERT_NE(param, nullptr);
  ASSERT_NE(param->TokAnd, nullptr);
  EXPECT_EQ(param->TokAnd->PosStart() - param->TokColon->PosStart(), code.find("and") - code.find(':'));
}

// The separator "and" and the boolean "and" are one: a chain is a single conjunction.
TEST(TestGenericParameterCompConstraint, test_constraint_chain_is_one_expression) {
  const auto param = ParseParam("cmp w: U32 and w > 0_u32 and w <= 128_u32");
  ASSERT_NE(param, nullptr);
  EXPECT_EQ(TopOp(*param), spp::lex::SppTokenType::KW_AND);
  EXPECT_EQ(param->ToString(), "cmp w: U32 and ((w > 0_u32) and (w <= 128_u32))");
}

// Ordinary precedence: "n == 0 or n > 8" is "(n == 0) or (n > 8)". A binary expression prints bracketed.
TEST(TestGenericParameterCompConstraint, test_constraint_uses_expression_precedence) {
  const auto param = ParseParam("cmp n: U32 and n == 0_u32 or n > 8_u32");
  ASSERT_NE(param, nullptr);
  EXPECT_EQ(TopOp(*param), spp::lex::SppTokenType::KW_OR);
}

// The "=" of a default ends the constraint: assignment is a statement, never part of an expression.
TEST(TestGenericParameterCompConstraint, test_optional_with_constraint) {
  const auto param = ParseParam("cmp cap: USize and cap > 0_uz = 16_uz");
  ASSERT_NE(param, nullptr);
  ASSERT_NE(param->CompConstraint, nullptr);
  ASSERT_NE(param->CompDefault, nullptr);
  EXPECT_TRUE(param->IsOptional());
  EXPECT_EQ(TopOp(*param), spp::lex::SppTokenType::TK_GT);
  EXPECT_EQ(param->CompDefault->ToString(), "16_uz");
  EXPECT_EQ(param->ToString(), "cmp cap: USize and (cap > 0_uz) = 16_uz");
}

TEST(TestGenericParameterCompConstraint, test_variadic_with_constraint) {
  const auto param = ParseParam("cmp ..ws: U32 and ws > 0_u32");
  ASSERT_NE(param, nullptr);
  ASSERT_NE(param->CompConstraint, nullptr);
  EXPECT_TRUE(param->IsVariadic());
  EXPECT_EQ(param->ToString(), "cmp ..ws: U32 and (ws > 0_u32)");
}

// A variant comp type still ends at the first "and": a type never consumes one.
TEST(TestGenericParameterCompConstraint, test_variant_type_before_constraint) {
  const auto param = ParseParam("cmp x: S32 or Bool and true");
  ASSERT_NE(param, nullptr);
  ASSERT_NE(param->CompConstraint, nullptr);
  EXPECT_EQ(param->CompConstraint->ToString(), "true");
}

TEST(TestGenericParameterCompConstraint, test_clone_keeps_constraint) {
  const auto param = ParseParam("cmp n: USize and n > 0_uz = 1_uz");
  ASSERT_NE(param, nullptr);
  const auto clone = spp::asts::AstClone(param);
  ASSERT_NE(clone->CompConstraint, nullptr);
  // Never analysed, so shared.
  EXPECT_EQ(clone->CompConstraint.get(), param->CompConstraint.get());
  EXPECT_EQ(clone->ToString(), param->ToString());
}

// A use site's required copy of an optional parameter still carries its constraint.
TEST(TestGenericParameterCompConstraint, test_optional_to_required_keeps_constraint) {
  auto parser = spp::parse::ParserSpp(spp::lex::Lexer("[cmp n: USize and n > 0_uz = 1_uz]").Lex());
  const auto group = parser.ParseGenericParameterGroup();
  ASSERT_NE(group, nullptr);
  const auto required = group->OptionalToRequired();
  ASSERT_EQ(required->Params.size(), 1uz);
  EXPECT_FALSE(required->Params[0]->IsOptional());
  EXPECT_EQ(required->Params[0]->ToString(), "cmp n: USize and (n > 0_uz)");
}

// Each parameter's constraint ends at the "," before the next parameter.
TEST(TestGenericParameterCompConstraint, test_group_of_constrained_parameters) {
  auto parser = spp::parse::ParserSpp(spp::lex::Lexer("[cmp a: U32 and a > b, cmp b: U32 and b > 0_u32, T]").Lex());
  const auto group = parser.ParseGenericParameterGroup();
  ASSERT_NE(group, nullptr);
  ASSERT_EQ(group->Params.size(), 3uz);
  EXPECT_EQ(group->Params[0]->ToString(), "cmp a: U32 and (a > b)");
  EXPECT_EQ(group->Params[1]->ToString(), "cmp b: U32 and (b > 0_u32)");
  EXPECT_EQ(group->Params[2]->CompConstraint, nullptr);
}

// A constraint is any expression: calls, postfix keywords and static members parse as in a body.
TEST(TestGenericParameterCompConstraint, test_constraint_of_calls_and_members) {
  for (auto const *code : {"cmp n: USize and is_pow2(n)", "cmp b: Bool and b.not", "cmp n: U32 and n < Self::k"}) {
    const auto param = ParseParam(code);
    ASSERT_NE(param, nullptr) << code;
    EXPECT_NE(param->CompConstraint, nullptr) << code;
  }
}

// A default after a constraint is a whole expression of its own.
TEST(TestGenericParameterCompConstraint, test_expression_default_after_constraint) {
  const auto param = ParseParam("cmp n: USize and n > 0_uz = 1_uz + 2_uz");
  ASSERT_NE(param, nullptr);
  EXPECT_EQ(TopOp(*param), spp::lex::SppTokenType::TK_GT);
  ASSERT_NE(param->CompDefault, nullptr);
  EXPECT_EQ(param->CompDefault->ToString(), "(1_uz + 2_uz)");
}

// Analysis (step 2): a constraint is a Bool comp-time expression over its group's parameters, constants and "cmp fun"s,
// analysed where the group is declared. Whether arguments meet it is a later step: none of these instantiate one that
// fails.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_constraint_forms, R"(
  cls SizedInteger[cmp w: U32 and w > 0_u32 and w <= 128_u32, cmp signed: Bool] { }
  fun trunc[cmp this_w: U32, cmp that_w: U32 and that_w > this_w]() -> Void { }
  fun ored[cmp n: U32 and n == 0_u32 or n > 8_u32]() -> Void { }
  fun negated[cmp b: Bool and b.not]() -> Void { }
  fun bracketed[cmp n: U32 and (n > 0_u32 and n < 9_u32) and n != 4_u32]() -> Void { }
  cls Ring[T, cmp cap: USize and cap > 0_uz and cap < 64_uz = 16_uz] { }

  fun f() -> Void {
    let x = SizedInteger[8_u32, true]()
    trunc[8_u32, 16_u32]()
  }
)");

// Every parameter of the group is in scope, earlier or later.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_constraint_naming_a_later_parameter, R"(
  fun f[cmp a: U32 and a > b, cmp b: U32]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_constraint_calling_a_cmp_function, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz }
  cls Ring[cmp cap: USize and is_pow2(cap)] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_constraint_reading_constants, R"(
  cmp lim: U32 = 4_u32
  cls C { }
  sup C { !public cmp k: U32 = 4_u32 }
  fun f[cmp n: U32 and n < lim and n < C::k]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_constraint_reading_a_self_constant, R"(
  cls D[cmp n: U32] { }
  sup [cmp n: U32] D[n] { cmp k: U32 = 2_u32 }
  sup [cmp n: U32 and n > Self::k] D[n] {
    !public fun g(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_method_constraint_naming_its_block_parameter, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize] Foo[n] {
    !public fun f[cmp m: USize and m < n](&self) -> Void { }
  }

  fun g() -> Void {
    Foo[4_uz]().f[2_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_not_bool,
  SppExpressionNotBooleanError, R"(
  fun f[cmp n: U32 and n + 1_u32]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_calling_a_runtime_function,
  SppCompTimeConstantError, R"(
  fun g(n: U32) -> Bool { ret true }
  fun f[cmp n: U32 and g(n)]() -> Void { }
)");

// A runtime call is found wherever it is: behind an operator, in an operand of one, or passed to a "cmp fun".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_calling_a_runtime_function_on_the_right,
  SppCompTimeConstantError, R"(
  fun g() -> U32 { ret 1_u32 }
  fun f[cmp n: U32 and n > g()]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_calling_a_runtime_function_inside_an_operand,
  SppCompTimeConstantError, R"(
  fun g() -> U32 { ret 1_u32 }
  fun f[cmp n: U32 and n > 1_u32 + g()]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_calling_a_runtime_function_in_an_argument,
  SppCompTimeConstantError, R"(
  cmp fun id(a: U32) -> U32 { ret a }
  fun g() -> U32 { ret 1_u32 }
  fun f[cmp n: U32 and id(g()) < n]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_reading_an_attribute,
  SppCompTimeConstantError, R"(
  cls C[cmp n: U32 and n > a] {
    a: U32
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_naming_an_unknown_identifier,
  SppIdentifierUnknownError, R"(
  fun f[cmp n: U32 and m > 0_u32]() -> Void { }
)");

// A function's runtime parameters are declared after its generic ones, so a constraint cannot see them.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_naming_a_runtime_parameter,
  SppIdentifierUnknownError, R"(
  fun f[cmp n: U32 and n > x](x: U32) -> Void { }
)");

// A pack's constraint names its element, so holds per element.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_pack_constraint_names_its_element, R"(
  fun widths[cmp ..ws: U32 and ws > 0_u32]() -> Void { }
)");

// A pack's constraint is analysed with its name standing for one element (step 7).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_pack_constraint_not_bool,
  SppExpressionNotBooleanError, R"(
  fun widths[cmp ..ws: U32 and ws + 1_u32]() -> Void { }
)");

// Concrete checks (step 3): every argument of a use substituted into each atom, folded, and E78 where one is false
// (E51 wrapping it for a call's overload). Everywhere comp arguments are given: calls, types in signatures and bodies,
// class instantiation, alias targets, sup heads, and a concrete default at its declaration.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_class_argument,
  SppGenericConstraintError, R"(
  cls Matrix[T, cmp n: USize and n > 0_uz, cmp m: USize and m > 0_uz] { }

  fun f() -> Void {
    let x = Matrix[F32, 0_uz, 3_uz]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_class_arguments, R"(
  cls Matrix[T, cmp n: USize and n > 0_uz, cmp m: USize and m > 0_uz] { }

  fun f() -> Void {
    let x = Matrix[F32, 2_uz, 3_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_type_in_a_signature,
  SppGenericConstraintError, R"(
  cls Matrix[T, cmp n: USize and n > 0_uz] { }
  fun f(x: Matrix[F32, 0_uz]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_alias_target,
  SppGenericConstraintError, R"(
  cls Matrix[T, cmp n: USize and n > 0_uz] { }
  type M0 = Matrix[F32, 0_uz]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_sup_head,
  SppGenericConstraintError, R"(
  cls Matrix[T, cmp n: USize and n > 0_uz] { }
  sup Matrix[F32, 0_uz] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_explicit_call_argument,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }

  fun f() -> Void {
    g[1_u32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_explicit_call_argument, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }

  fun f() -> Void {
    g[3_u32]()
  }
)");

// "that_w" is inferred from the argument's type (S32 is SizedIntegerSigned[32_u32]) and checked against "this_w".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_inferred_argument_across_parameters, R"(
  use std::num::sized_integer_signed::SizedIntegerSigned
  fun trunc[cmp this_w: U32, cmp that_w: U32 and that_w > this_w](v: SizedIntegerSigned[that_w]) -> Void { }

  fun f() -> Void {
    let x: S32 = 1
    trunc[16_u32](x)
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_inferred_argument_across_parameters,
  SppFunctionCallNoValidSignaturesError, R"(
  use std::num::sized_integer_signed::SizedIntegerSigned
  fun trunc[cmp this_w: U32, cmp that_w: U32 and that_w > this_w](v: SizedIntegerSigned[that_w]) -> Void { }

  fun f() -> Void {
    let x: S32 = 1
    trunc[64_u32](x)
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_cmp_function_constraint, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  cls Ring[cmp cap: USize and is_pow2(cap)] { }

  fun f() -> Void {
    let r = Ring[16_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_cmp_function_constraint,
  SppGenericConstraintError, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  cls Ring[cmp cap: USize and is_pow2(cap)] { }

  fun f() -> Void {
    let r = Ring[12_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_bool_atom,
  SppGenericConstraintError, R"(
  cls Flag[cmp b: Bool and b] { }

  fun f() -> Void {
    let x = Flag[false]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_negated_atom,
  SppGenericConstraintError, R"(
  cls Flag[cmp b: Bool and b.not] { }

  fun f() -> Void {
    let x = Flag[true]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_against_a_constant_through_a_type,
  SppFunctionCallNoValidSignaturesError, R"(
  cls C { }
  sup C { !public cmp k: U32 = 4_u32 }
  fun g[cmp n: U32 and n < C::k]() -> Void { }

  fun f() -> Void {
    g[5_u32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_or_atom, R"(
  fun g[cmp n: U32 and n == 0_u32 or n > 8_u32]() -> Void { }

  fun f() -> Void {
    g[0_u32]()
    g[9_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_or_atom,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n == 0_u32 or n > 8_u32]() -> Void { }

  fun f() -> Void {
    g[4_u32]()
  }
)");

// A concrete argument inside a generic body is checked there, as anywhere.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_concrete_argument_inside_a_generic,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[T]() -> Void { g[1_u32]() }
)");

// A concrete default is checked where it is declared, even unused.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_default_at_its_declaration,
  SppGenericConstraintError, R"(
  cls Ring[cmp cap: USize and cap > 0_uz = 0_uz] { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_default, R"(
  cls Ring[cmp cap: USize and cap > 0_uz = 16_uz] { }

  fun f() -> Void {
    let r = Ring()
  }
)");

// An atom of a default naming another parameter is checked at each use, which binds that one too.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_default_against_another_parameter, R"(
  cls R[cmp a: USize, cmp b: USize and b > a = 4_uz] { }

  fun f() -> Void {
    let r = R[1_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_default_against_another_parameter,
  SppGenericConstraintError, R"(
  cls R[cmp a: USize, cmp b: USize and b > a = 4_uz] { }

  fun f() -> Void {
    let r = R[9_uz]()
  }
)");

// A symbolic argument must be implied by the enclosing generic's own constraints (step 4; more in the implication
// suite below).
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_symbolic_arg_not_implied,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32]() -> Void { g[a]() }
)");

// An alias's own parameters are analysed where it is declared, as a class's are.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_alias_constraint_not_bool,
  SppExpressionNotBooleanError, R"(
  cls Box[cmp n: USize] { }
  type R[cmp n: USize and n + 1_uz] = Box[n]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_alias_default_at_its_declaration,
  SppGenericConstraintError, R"(
  cls Box[cmp n: USize] { }
  type R[cmp n: USize and n > 0_uz = 0_uz] = Box[n]
)");

// More analysis shapes: what is not a Bool, whatever it is made of, and what a constraint may name.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_a_bare_integer_parameter,
  SppExpressionNotBooleanError, R"(
  fun f[cmp n: U32 and n]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_invalid_constraint_a_cmp_function_not_returning_bool,
  SppExpressionNotBooleanError, R"(
  cmp fun twice(n: U32) -> U32 { ret n + n }
  fun f[cmp n: U32 and twice(n)]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_constraint_a_bare_bool_parameter, R"(
  fun f[cmp b: Bool and b]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_method_constraint_naming_its_own_and_its_block_parameters, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize] Foo[n] {
    !public fun f[cmp a: USize and a < n and a > b, cmp b: USize](&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintAnalysis,
  test_valid_alias_constraint_naming_a_later_parameter, R"(
  cls Box[cmp a: USize, cmp b: USize] { }
  type R[cmp a: USize and a > b, cmp b: USize] = Box[a, b]
)");

// More concrete checks: where each error points, and which atom fails.
SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericParameterCompConstraintCheck,
  test_invalid_class_argument_points_at_the_value,
  SppGenericConstraintError, "0_uz", R"(
  cls Matrix[T, cmp n: USize and n > 0_uz] { }

  fun f() -> Void {
    let x = Matrix[F32, 0_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericParameterCompConstraintCheck,
  test_invalid_class_argument_through_a_constant_points_at_the_name,
  SppGenericConstraintError, "none", R"(
  cmp none: USize = 0_uz
  cls Matrix[T, cmp n: USize and n > 0_uz] { }

  fun f() -> Void {
    let x = Matrix[F32, none]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericParameterCompConstraintCheck,
  test_invalid_default_points_at_the_default,
  SppGenericConstraintError, "0_uz", R"(
  cls Ring[cmp cap: USize and cap > 0_uz = 0_uz] { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_first_atom_of_a_chain,
  SppGenericConstraintError, R"(
  cls W[cmp w: U32 and w > 0_u32 and w <= 128_u32] { }

  fun f() -> Void {
    let x = W[0_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_last_atom_of_a_chain,
  SppGenericConstraintError, R"(
  cls W[cmp w: U32 and w > 0_u32 and w <= 128_u32] { }

  fun f() -> Void {
    let x = W[200_u32]()
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_valid_every_atom_of_a_chain, R"(
  cls W[cmp w: U32 and w > 0_u32 and w <= 128_u32] { }

  fun f() -> Void {
    let x = W[1_u32]()
    let y = W[128_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_type_annotation_in_a_body,
  SppGenericConstraintError, R"(
  cls Matrix[T, cmp n: USize and n > 0_uz] { }

  fun f(m: Matrix[F32, 1_uz]) -> Void {
    let x: Matrix[F32, 0_uz] = m
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCheck,
  test_invalid_alias_argument_against_its_own_constraint,
  SppGenericConstraintError, R"(
  cls M[cmp n: USize] { }
  type A[cmp k: USize and k > 0_uz] = M[k]

  fun f() -> Void {
    let x = A[0_uz]()
  }
)");

// Implication (step 4): inside a generic, an argument still naming the enclosing declaration's parameters must be
// implied by that declaration's own atoms, compared once normalised ("comp_constraints::IsAtomImplied"), with no
// arithmetic. It is checked everywhere a concrete one is: calls, inferred arguments, signatures, attributes, alias
// targets and sup heads.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_stated_by_the_caller, R"(
  use std::num::sized_integer_signed::SizedIntegerSigned
  fun trunc[cmp this_w: U32, cmp that_w: U32 and that_w > this_w](v: SizedIntegerSigned[that_w]) -> Void { }
  fun outer[cmp a: U32, cmp b: U32 and a > b](v: SizedIntegerSigned[a]) -> Void { trunc[b, a](v) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_not_stated_by_the_caller,
  SppFunctionCallNoValidSignaturesError, R"(
  use std::num::sized_integer_signed::SizedIntegerSigned
  fun trunc[cmp this_w: U32, cmp that_w: U32 and that_w > this_w](v: SizedIntegerSigned[that_w]) -> Void { }
  fun bad[cmp a: U32, cmp b: U32](v: SizedIntegerSigned[a]) -> Void { trunc[b, a](v) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_the_same_atom, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32 and a > 2_u32]() -> Void { g[a]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_one_of_several_facts, R"(
  use std::num::sized_integer_signed::SizedIntegerSigned
  fun trunc[cmp this_w: U32, cmp that_w: U32 and that_w > this_w](v: SizedIntegerSigned[that_w]) -> Void { }
  fun outer[cmp a: U32 and a < 64_u32, cmp b: U32 and a > b and b > 1_u32](v: SizedIntegerSigned[a]) -> Void {
    trunc[b, a](v)
  }
)");

// Normalisation: an ordering faces one way, so "b < a" is "a > b".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_reversed_ordering, R"(
  fun h[cmp x: U32, cmp y: U32 and x > y]() -> Void { }
  fun f[cmp a: U32, cmp b: U32 and b < a]() -> Void { h[a, b]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_reversed_non_strict_ordering, R"(
  fun h[cmp x: U32, cmp y: U32 and x >= y]() -> Void { }
  fun f[cmp a: U32, cmp b: U32 and b <= a]() -> Void { h[a, b]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_non_strict_does_not_imply_strict,
  SppFunctionCallNoValidSignaturesError, R"(
  fun h[cmp x: U32, cmp y: U32 and x > y]() -> Void { }
  fun f[cmp a: U32, cmp b: U32 and a >= b]() -> Void { h[a, b]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_equality_operands_in_either_order, R"(
  fun h[cmp x: U32, cmp y: U32 and x == y]() -> Void { }
  fun f[cmp a: U32, cmp b: U32 and b == a]() -> Void { h[a, b]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_inequality_operands_in_either_order, R"(
  fun h[cmp x: U32, cmp y: U32 and x != y]() -> Void { }
  fun f[cmp a: U32, cmp b: U32 and b != a]() -> Void { h[a, b]() }
)");

// A negated comparison of integers is the opposite comparison: "(b >= a).not" is "a > b".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_negated_integer_comparison, R"(
  fun h[cmp x: U32, cmp y: U32 and x > y]() -> Void { }
  fun f[cmp a: U32, cmp b: U32 and (b >= a).not]() -> Void { h[a, b]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_negated_equality, R"(
  fun h[cmp x: U32, cmp y: U32 and x != y]() -> Void { }
  fun f[cmp a: U32, cmp b: U32 and (a == b).not]() -> Void { h[a, b]() }
)");

// Not of floats: NaN makes "not (y >= x)" differ from "x > y".
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_negated_float_comparison,
  SppFunctionCallNoValidSignaturesError, R"(
  fun h[cmp x: F32, cmp y: F32 and x > y]() -> Void { }
  fun f[cmp x: F32, cmp y: F32 and (y >= x).not]() -> Void { h[x, y]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_reversed_float_ordering, R"(
  fun h[cmp x: F32, cmp y: F32 and x > y]() -> Void { }
  fun f[cmp x: F32, cmp y: F32 and y < x]() -> Void { h[x, y]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_bool_compared_with_true, R"(
  fun h[cmp f: Bool and f]() -> Void { }
  fun g[cmp b: Bool and b == true]() -> Void { h[b]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_bool_not_and_compared_with_false, R"(
  fun h[cmp f: Bool and f.not]() -> Void { }
  fun g[cmp b: Bool and b == false]() -> Void { h[b]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_bool_not_stated,
  SppFunctionCallNoValidSignaturesError, R"(
  fun h[cmp f: Bool and f]() -> Void { }
  fun g[cmp b: Bool]() -> Void { h[b]() }
)");

// An equality fact is substituted in: "a == 4_u32" implies "a > 2_u32".
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_by_an_equality_fact, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32 and a == 4_u32]() -> Void { g[a]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_by_an_equality_fact_that_folds_false,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32 and a == 1_u32]() -> Void { g[a]() }
)");

// No arithmetic: a stronger bound is not a weaker one, and an operation on a parameter is no fact of it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_stronger_bound,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32 and a > 5_u32]() -> Void { g[a]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_operation_on_a_parameter,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32 and a > 2_u32]() -> Void { g[a + 1_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_or_atom_stated, R"(
  fun h[cmp n: U32 and n == 0_u32 or n > 8_u32]() -> Void { }
  fun f[cmp a: U32 and a == 0_u32 or a > 8_u32]() -> Void { h[a]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_or_atom_by_an_equality_fact, R"(
  fun h[cmp n: U32 and n == 0_u32 or n > 8_u32]() -> Void { }
  fun f[cmp a: U32 and a == 0_u32]() -> Void { h[a]() }
)");

// An "or" is one atom: a fact matching one of its halves is not it.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_or_atom_from_one_half,
  SppFunctionCallNoValidSignaturesError, R"(
  fun h[cmp n: U32 and n == 0_u32 or n > 8_u32]() -> Void { }
  fun f[cmp a: U32 and a > 8_u32]() -> Void { h[a]() }
)");

// A constant through a type is its value on both sides, whenever each was keyed.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_fact_naming_a_constant, R"(
  cls C { }
  sup C { !public cmp k: U32 = 4_u32 }
  fun h[cmp n: U32 and n < C::k]() -> Void { }
  fun f[cmp a: U32 and a < C::k]() -> Void { h[a]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_cmp_function_stated, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  cls Ring[cmp cap: USize and is_pow2(cap)] { }
  fun f[cmp c: USize and is_pow2(c)]() -> Void { let r = Ring[c]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_cmp_function_not_stated,
  SppGenericConstraintError, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  cls Ring[cmp cap: USize and is_pow2(cap)] { }
  fun f[cmp c: USize]() -> Void { let r = Ring[c]() }
)");

// A concrete argument inside a template is not symbolic: its "cmp fun" atom is checked by each instance.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_concrete_cmp_function_argument_in_a_template, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  cls Ring[cmp cap: USize and is_pow2(cap)] { }
  fun f[T]() -> Void { let r = Ring[16_uz]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_inferred_argument_stated, R"(
  use std::num::sized_integer_signed::SizedIntegerSigned
  fun h[cmp k: U32 and k > 8_u32](v: SizedIntegerSigned[k]) -> Void { }
  fun f[cmp w: U32 and w > 8_u32](v: SizedIntegerSigned[w]) -> Void { h(v) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_inferred_argument_not_stated,
  SppFunctionCallNoValidSignaturesError, R"(
  use std::num::sized_integer_signed::SizedIntegerSigned
  fun h[cmp k: U32 and k > 8_u32](v: SizedIntegerSigned[k]) -> Void { }
  fun f[cmp w: U32](v: SizedIntegerSigned[w]) -> Void { h(v) }
)");

// Every place a symbolic argument is written restates what it needs, as a type constraint is restated.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_signature_type_stated, R"(
  cls M[cmp n: USize and n > 0_uz] { }
  fun f[cmp k: USize and k > 0_uz](x: M[k]) -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_signature_type_not_stated,
  SppGenericConstraintError, R"(
  cls M[cmp n: USize and n > 0_uz] { }
  fun f[cmp k: USize](x: M[k]) -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_attribute_type_stated, R"(
  cls Inner[cmp n: USize and n > 0_uz] { }
  cls Outer[cmp n: USize and n > 0_uz] { i: Inner[n] }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_attribute_type_not_stated,
  SppGenericConstraintError, R"(
  cls Inner[cmp n: USize and n > 0_uz] { }
  cls Outer[cmp n: USize] { i: Inner[n] }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_alias_target_stated, R"(
  cls M[cmp n: USize and n > 0_uz] { }
  type A[cmp k: USize and k > 0_uz] = M[k]
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_alias_target_not_stated,
  SppGenericConstraintError, R"(
  cls M[cmp n: USize and n > 0_uz] { }
  type A[cmp k: USize] = M[k]
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_sup_head_stated, R"(
  cls M[cmp n: USize and n > 0_uz] { }
  sup [cmp n: USize and n > 0_uz] M[n] {
    !public fun me(&self) -> Void { let m = M[n]() }
  }

  fun f() -> Void { M[2_uz]().me() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_sup_head_not_stated,
  SppGenericConstraintError, R"(
  cls M[cmp n: USize and n > 0_uz] { }
  sup [cmp n: USize] M[n] { }
)");

// A method's use of its block's parameter reads the block's facts.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_method_using_its_block_parameter, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  cls Foo[cmp n: U32] { }
  sup [cmp n: U32 and n > 2_u32] Foo[n] {
    !public fun f(&self) -> Void { g[n]() }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_method_using_its_block_parameter_not_stated,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  cls Foo[cmp n: U32] { }
  sup [cmp n: U32] Foo[n] {
    !public fun f(&self) -> Void { g[n]() }
  }
)");

// An instance's arguments are concrete: a template that states its facts is checked by them where it is used.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_valid_instance_of_a_stating_template, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32 and a > 2_u32]() -> Void { g[a]() }
  fun t() -> Void { f[5_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintImplication,
  test_invalid_instance_of_a_stating_template,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun f[cmp a: U32 and a > 2_u32]() -> Void { g[a]() }
  fun t() -> Void { f[1_u32]() }
)");

// Sup filtering (step 5): a block whose constraint the instance fails does not attach, so its methods and its "ext" are
// absent there, as a block whose type constraint fails is. On a type naming an enclosing generic's parameters, a block
// attaches only where their constraints imply its own.
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_invalid_method_of_a_block_the_instance_fails,
  SppIdentifierUnknownError, R"(
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] {
    !public fun first(&self) -> Void { }
  }

  fun f() -> Void { Arr2[S32, 0_uz]().first() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_valid_method_of_a_block_the_instance_meets, R"(
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] {
    !public fun first(&self) -> Void { }
  }

  fun f() -> Void { Arr2[S32, 3_uz]().first() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_invalid_static_method_of_a_block_the_type_fails,
  SppIdentifierUnknownError, R"(
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] {
    !public fun make() -> Void { }
  }

  fun f() -> Void { Arr2[S32, 0_uz]::make() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_valid_symbolic_receiver_stated, R"(
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] {
    !public fun first(&self) -> Void { }
  }

  fun f[cmp k: USize and k > 0_uz](a: Arr2[S32, k]) -> Void { a.first() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_invalid_symbolic_receiver_not_stated,
  SppIdentifierUnknownError, R"(
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] {
    !public fun first(&self) -> Void { }
  }

  fun f[cmp k: USize](a: Arr2[S32, k]) -> Void { a.first() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_valid_extension_the_instance_meets, R"(
  cls Z { }
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] ext Z { }
  fun need[T: Z](x: T) -> Void { }

  fun f() -> Void { need(Arr2[S32, 1_uz]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_invalid_extension_the_instance_fails,
  SppFunctionCallNoValidSignaturesError, R"(
  cls Z { }
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] ext Z { }
  fun need[T: Z](x: T) -> Void { }

  fun f() -> Void { need(Arr2[S32, 0_uz]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_valid_cmp_function_block_the_instance_meets, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  cls Ring[cmp n: USize] { }
  sup [cmp n: USize and is_pow2(n)] Ring[n] {
    !public fun g(&self) -> Void { }
  }

  fun f() -> Void { Ring[16_uz]().g() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_invalid_cmp_function_block_the_instance_fails,
  SppIdentifierUnknownError, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  cls Ring[cmp n: USize] { }
  sup [cmp n: USize and is_pow2(n)] Ring[n] {
    !public fun g(&self) -> Void { }
  }

  fun f() -> Void { Ring[12_uz]().g() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_valid_block_relating_two_parameters, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize and a > b] P[a, b] {
    !public fun g(&self) -> Void { }
  }

  fun f() -> Void { P[3_uz, 1_uz]().g() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintSupFiltering,
  test_invalid_block_relating_two_parameters,
  SppIdentifierUnknownError, R"(
  cls P[cmp a: USize, cmp b: USize] { }
  sup [cmp a: USize, cmp b: USize and a > b] P[a, b] {
    !public fun g(&self) -> Void { }
  }

  fun f() -> Void { P[1_uz, 3_uz]().g() }
)");

// Ordering (step 6): overloads and blocks differing only by their constraints are separate, ordered as type
// constraints' are ("narrower-overload-wins"): a call both take alike makes the one whose constraint implies the
// other's; two whose constraints imply each other conflict; two where neither does are ambiguous where both apply.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_overloads_differing_only_by_constraint, R"(
  fun g[cmp n: U32 and n == 0_u32]() -> S32 { ret 1 }
  fun g[cmp n: U32 and n > 0_u32]() -> S32 { ret 2 }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_blocks_differing_only_by_constraint, R"(
  cls Arr2[T, cmp n: USize] { }
  sup [T, cmp n: USize and n == 0_uz] Arr2[T, n] { !public fun f(&self) -> Void { } }
  sup [T, cmp n: USize and n > 0_uz] Arr2[T, n] { !public fun f(&self) -> Void { } }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_constrained_overload_beats_unconstrained, R"(
  fun g[cmp n: U32 and n == 0_u32]() -> Bool { ret true }
  fun g[cmp n: U32]() -> S32 { ret 1 }

  fun f() -> Void {
    let a = g[0_u32]()
    let b: Bool = a
    let c = g[5_u32]()
    let d: S32 = c
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_overload_implying_the_other_wins, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> S32 { ret 1 }
  fun g[cmp n: U32 and n > 2_u32 and n < 9_u32]() -> Bool { ret true }

  fun f() -> Void {
    let a = g[5_u32]()
    let b: Bool = a
    let c = g[10_u32]()
    let d: S32 = c
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_invalid_unordered_overloads_both_applying,
  SppFunctionCallOverloadAmbiguousError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun g[cmp n: U32 and n < 9_u32]() -> Void { }

  fun f() -> Void { g[5_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_unordered_overloads_one_applying, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun g[cmp n: U32 and n < 2_u32]() -> Void { }

  fun f() -> Void {
    g[5_u32]()
    g[1_u32]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_invalid_overloads_with_equivalent_constraints,
  SppFunctionPrototypeConflictError, R"(
  fun g[cmp n: U32 and n > 2_u32]() -> Void { }
  fun g[cmp n: U32 and 2_u32 < n]() -> Void { }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_constrained_block_method_beats_unconstrained, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize] Foo[n] {
    !public fun g(&self) -> S32 { ret 1 }
  }
  sup [cmp n: USize and n > 0_uz] Foo[n] {
    !public fun g(&self) -> Bool { ret true }
  }

  fun f() -> Void {
    let a = Foo[3_uz]().g()
    let b: Bool = a
    let c = Foo[0_uz]().g()
    let d: S32 = c
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_invalid_block_methods_with_equivalent_constraints,
  SppFunctionPrototypeConflictError, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize and n > 0_uz] Foo[n] {
    fun g(&self) -> Void { }
  }
  sup [cmp n: USize and 0_uz < n] Foo[n] {
    fun g(&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_narrower_extension_replaces_its_twin, R"(
  cls Z { }
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize] Foo[n] ext Z { }
  sup [cmp n: USize and n > 0_uz] Foo[n] ext Z { }

  fun f() -> Void {
    let a = Foo[3_uz]()
    let b = Foo[0_uz]()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_invalid_unordered_extensions_both_applying,
  SppSuperimpositionDoubleExtensionError, R"(
  cls Z { }
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize and n > 2_uz] Foo[n] ext Z { }
  sup [cmp n: USize and n < 9_uz] Foo[n] ext Z { }

  fun f() -> Void { let a = Foo[5_uz]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_invalid_extensions_with_equivalent_constraints,
  SppSuperimpositionDoubleExtensionError, R"(
  cls Z { }
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize and n > 0_uz] Foo[n] ext Z { }
  sup [cmp n: USize and 0_uz < n] Foo[n] ext Z { }
)");

// Blocks with disjoint constraints never apply to one instance, so what they declare does not clash.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_valid_disjoint_blocks_declaring_one_type_name, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize and n == 0_uz] Foo[n] { type X = S32 }
  sup [cmp n: USize and n > 0_uz] Foo[n] { type X = Bool }
)");

// Blocks neither of whose constraints implies the other's both apply to "Foo[5_uz]", so their statements clash there
// ("sup_attachment::SettleMemberClashes").
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintOrdering,
  test_invalid_overlapping_blocks_declaring_one_type_name,
  SppIdentifierDuplicateError, R"(
  cls Foo[cmp n: USize] { }
  sup [cmp n: USize and n > 2_uz] Foo[n] { type X = S32 }
  sup [cmp n: USize and n < 9_uz] Foo[n] { type X = Bool }

  fun f() -> Void { let a = Foo[5_uz]() }
)");

// Packs (step 7): a pack's constraint holds per element, its name standing for the element checked. A forwarded pack's
// one element is the enclosing pack, implied by its own constraint. A constraint relating a value to a pack is E100.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_every_element_meets, R"(
  fun widths[cmp ..ws: U32 and ws > 0_u32 and ws <= 128_u32]() -> Void { }

  fun f() -> Void {
    widths[8_u32, 16_u32, 32_u32]()
    widths[64_u32]()
    widths()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_an_element_fails_the_first_atom,
  SppFunctionCallNoValidSignaturesError, R"(
  fun widths[cmp ..ws: U32 and ws > 0_u32 and ws <= 128_u32]() -> Void { }

  fun f() -> Void { widths[8_u32, 16_u32, 0_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_an_element_fails_a_later_atom,
  SppFunctionCallNoValidSignaturesError, R"(
  fun widths[cmp ..ws: U32 and ws > 0_u32 and ws <= 128_u32]() -> Void { }

  fun f() -> Void { widths[8_u32, 200_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_a_bool_element,
  SppFunctionCallNoValidSignaturesError, R"(
  fun flags[cmp ..bs: Bool and bs]() -> Void { }

  fun f() -> Void { flags[true, false]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_class_over_a_constrained_pack, R"(
  cls V[cmp ..ws: U32 and ws > 0_u32] { }

  fun f() -> Void { let v = V[1_u32, 2_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_class_over_a_constrained_pack,
  SppGenericConstraintError, R"(
  cls V[cmp ..ws: U32 and ws > 0_u32] { }

  fun f() -> Void { let v = V[1_u32, 0_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_cmp_function_constraint, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  fun pows[cmp ..ns: USize and is_pow2(ns)]() -> Void { }

  fun f() -> Void { pows[8_uz, 16_uz]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_cmp_function_constraint,
  SppFunctionCallNoValidSignaturesError, R"(
  cmp fun is_pow2(n: USize) -> Bool { ret n > 0_uz and (n & (n - 1_uz)) == 0_uz }
  fun pows[cmp ..ns: USize and is_pow2(ns)]() -> Void { }

  fun f() -> Void { pows[8_uz, 12_uz]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_constraint_calling_a_runtime_function,
  SppCompTimeConstantError, R"(
  fun g(n: U32) -> Bool { ret true }
  fun widths[cmp ..ws: U32 and g(ws)]() -> Void { }
)");

// A pack's constraint may name another parameter of its group: each element is checked with it bound.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_constraint_naming_a_scalar_parameter, R"(
  fun f[cmp n: U32, cmp ..ws: U32 and ws < n]() -> Void { }

  fun g() -> Void { f[10_u32, 1_u32, 2_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_constraint_naming_a_scalar_parameter,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[cmp n: U32, cmp ..ws: U32 and ws < n]() -> Void { }

  fun g() -> Void { f[2_u32, 1_u32, 5_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_forwarded_pack_stated, R"(
  fun widths[cmp ..ws: U32 and ws > 0_u32 and ws <= 128_u32]() -> Void { }
  fun outer[cmp ..vs: U32 and vs > 0_u32 and vs <= 128_u32]() -> Void { widths[vs]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_forwarded_pack_not_stated,
  SppFunctionCallNoValidSignaturesError, R"(
  fun widths[cmp ..ws: U32 and ws > 0_u32]() -> Void { }
  fun outer[cmp ..vs: U32]() -> Void { widths[vs]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_forwarded_pack_stating_one_atom_of_two,
  SppFunctionCallNoValidSignaturesError, R"(
  fun widths[cmp ..ws: U32 and ws > 0_u32 and ws <= 128_u32]() -> Void { }
  fun outer[cmp ..vs: U32 and vs > 0_u32]() -> Void { widths[vs]() }
)");

// A pack is no value (E123) in a constraint as anywhere: only its own constraint names it, standing for the element
// checked. An element ("ws.0") is a value, named by any constraint.
SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericParameterCompConstraintPacks,
  test_invalid_scalar_constraint_naming_a_pack,
  SppPackNotValueError, "ws", R"(
  fun f[cmp m: U32 and m > ws, cmp ..ws: U32]() -> Void { }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(
  TestGenericParameterCompConstraintPacks,
  test_invalid_pack_constraint_naming_another_pack,
  SppPackNotValueError, "xs", R"(
  cls T2[cmp ..xs: U32] { }
  sup [cmp ..xs: U32] T2[xs] {
    !public fun f[cmp ..ys: U32 and ys > xs](&self) -> Void { }
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_scalar_constraint_naming_a_pack_element, R"(
  fun f[cmp m: U32 and m > ws.0, cmp ..ws: U32]() -> Void { }
  fun g() -> Void { f[5_u32, 1_u32, 9_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_scalar_constraint_naming_a_pack_element_unmet,
  SppFunctionCallNoValidSignaturesError, R"(
  fun f[cmp m: U32 and m > ws.0, cmp ..ws: U32]() -> Void { }
  fun g() -> Void { f[5_u32, 7_u32, 1_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_pack_constraint_naming_another_packs_element, R"(
  cls T2[cmp ..xs: U32] { }
  sup [cmp ..xs: U32] T2[xs] {
    !public fun f[cmp ..ys: U32 and ys > xs.0](&self) -> Void { }
  }

  fun g() -> Void { T2[2_u32, 8_u32]().f[3_u32, 4_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_pack_constraint_naming_another_packs_element_unmet,
  SppFunctionCallNoValidSignaturesError, R"(
  cls T2[cmp ..xs: U32] { }
  sup [cmp ..xs: U32] T2[xs] {
    !public fun f[cmp ..ys: U32 and ys > xs.0](&self) -> Void { }
  }

  fun g() -> Void { T2[2_u32, 8_u32]().f[3_u32, 1_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_valid_pack_element_constraint_implied_in_a_generic, R"(
  fun f[cmp m: U32 and m > ws.0, cmp ..ws: U32]() -> Void { }
  fun g[cmp a: U32, cmp b: U32 and a > b]() -> Void { f[a, b]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintPacks,
  test_invalid_method_pack_constraint_on_a_pack_block,
  SppFunctionCallNoValidSignaturesError, R"(
  cls T2[cmp ..xs: U32] { }
  sup [cmp ..xs: U32] T2[xs] {
    !public fun f[cmp ..ys: U32 and ys > 2_u32](&self) -> Void { }
  }

  fun g() -> Void { T2[2_u32, 8_u32]().f[3_u32, 1_u32]() }
)");

// Call-bound parameters: an "ext" block's parameter only its super class names ("b" in "From[X[b]]") is bound by a
// call, not by the block's head, so its constraint is checked where the call infers it, and the block attaches
// whatever the constraint says. Blocks differing by such a constraint are told apart at each call.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_valid_disjoint_blocks_chosen_per_call, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b < a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b == a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void {
    let narrowed = X[32_u32]::from(X[64_u32]())
    let widened = X[64_u32]::from(X[32_u32]())
    let same = X[32_u32]::from(X[32_u32]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_invalid_overlapping_blocks_both_met,
  SppFunctionCallOverloadAmbiguousError, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b >= a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b <= a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void { let same = X[32_u32]::from(X[32_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_valid_overlapping_blocks_one_met, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b >= a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b <= a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void { let narrowed = X[32_u32]::from(X[64_u32]()) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_invalid_no_block_met,
  SppFunctionCallNoValidSignaturesError, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b < a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void { let same = X[32_u32]::from(X[32_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_valid_method_chosen_per_call, R"(
  cls X[cmp w: U32] { }
  cls Tag[T] { }
  sup [T] Tag[T] {
    !public !abstract_method
    fun tag(&self, that: T) -> U32 { }
  }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext Tag[X[b]] {
    fun tag(&self, that: X[b]) -> U32 { ret 1_u32 }
  }
  sup [cmp a: U32, cmp b: U32 and b < a] X[a] ext Tag[X[b]] {
    fun tag(&self, that: X[b]) -> U32 { ret 2_u32 }
  }

  fun f() -> Void {
    let narrower = X[32_u32]().tag(X[64_u32]())
    let wider = X[64_u32]().tag(X[32_u32]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_invalid_generic_caller_without_the_fact,
  SppFunctionCallNoValidSignaturesError, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b < a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun g[cmp n: U32]() -> Void { let x = X[n]::from(X[64_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_valid_generic_caller_with_the_fact, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b < a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun g[cmp n: U32 and 64_u32 > n]() -> Void { let x = X[n]::from(X[64_u32]()) }
  fun f() -> Void { g[32_u32]() }
)");

// Blocks are compared by their whole pattern (head and super class, "sup_blocks::BlockBinding"), so a call-bound
// parameter binds its twin: two equivalent blocks are E60 whatever binds them, even with no instance; blocks a call
// orders are settled at the call.
// A "cmp" or "type" statement of one name in blocks a call binds is settled as an "ext" or a method is: the call picks
// the block, so blocks neither within the other are no clash. Before, the statements alone raised E14.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_valid_disjoint_blocks_declaring_one_cmp, R"(
  cls Tag[T] { }
  sup [T] Tag[T] {
    !public cmp k: U32 = 0_u32
  }
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext Tag[X[b]] {
    cmp k: U32 = 1_u32
  }
  sup [cmp a: U32, cmp b: U32 and b < a] X[a] ext Tag[X[b]] {
    cmp k: U32 = 2_u32
  }

  fun f() -> Void { let x = X[32_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_valid_disjoint_blocks_declaring_one_type, R"(
  cls Tag[T] { }
  sup [T] Tag[T] {
    !public type K = U32
  }
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext Tag[X[b]] {
    type K = U32
  }
  sup [cmp a: U32, cmp b: U32 and b < a] X[a] ext Tag[X[b]] {
    type K = U64
  }

  fun f() -> Void { let x = X[32_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_invalid_identical_call_bound_blocks,
  SppSuperimpositionDoubleExtensionError, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void { let x = X[32_u32]() }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_invalid_identical_call_bound_blocks_never_instantiated,
  SppSuperimpositionDoubleExtensionError, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_invalid_identical_unconstrained_call_bound_blocks,
  SppSuperimpositionDoubleExtensionError, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp c: U32, cmp d: U32] X[c] ext std::cast::From[X[d]] {
    fun from(that: X[d]) -> Self { ret X[c]() }
  }

  fun f() -> Void { let x = X[32_u32]() }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_valid_ordered_call_bound_blocks_narrower_at_the_call, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a and b != 0_u32] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b != 0_u32] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void {
    let narrower = X[32_u32]::from(X[64_u32]())
    let wider = X[64_u32]::from(X[32_u32]())
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintCallBound,
  test_invalid_unordered_call_bound_blocks_both_met,
  SppFunctionCallOverloadAmbiguousError, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and b > a] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b != 0_u32] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void { let x = X[32_u32]::from(X[64_u32]()) }
)");

// A chain of comparisons is keyed as the "and" of its pairs, analysed or not ("ComparisonChainOf"). It was keyed as
// "(a < b) < c", a "Bool" against a number.
SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintChain,
  test_valid_value_within_a_chain, R"(
  fun g[cmp n: USize and 0_uz < n < 4_uz](x: Arr[U8, n]) -> USize { ret n }
  fun f() -> Void { let x = g([1_u8, 2_u8]) }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintChain,
  test_invalid_value_outside_a_chain,
  SppFunctionCallNoValidSignaturesError, R"(
  fun g[cmp n: USize and 0_uz < n < 2_uz](x: Arr[U8, n]) -> USize { ret n }
  fun f() -> Void { let x = g([1_u8, 2_u8]) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintChain,
  test_valid_chain_is_narrower_than_one_of_its_pairs, R"(
  cls X[cmp w: U32] { }
  sup [cmp a: U32, cmp b: U32 and 0_u32 < b < 100_u32] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }
  sup [cmp a: U32, cmp b: U32 and b < 100_u32] X[a] ext std::cast::From[X[b]] {
    fun from(that: X[b]) -> Self { ret X[a]() }
  }

  fun f() -> Void { let x = X[32_u32]::from(X[64_u32]()) }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestGenericParameterCompConstraintChain,
  test_valid_chain_as_a_comp_argument, R"(
  cls W[cmp b: Bool] { }
  fun g[cmp n: USize](x: W[1_uz < n < 5_uz], y: Arr[U8, n]) -> Void { }
  fun made() -> W[1_u32 < 2_u32 < 1_u32] { ret W[false]() }

  fun f() -> Void {
    g(W[true](), [1_u8, 2_u8])
    let a: W[false] = made()
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestGenericParameterCompConstraintChain,
  test_invalid_chain_as_a_comp_argument_of_another_value,
  SppTypeMismatchError, R"(
  cls W[cmp b: Bool] { }
  fun made() -> W[1_u32 < 2_u32 < 1_u32] { ret W[false]() }
  fun f() -> Void { let a: W[true] = made() }
)");
