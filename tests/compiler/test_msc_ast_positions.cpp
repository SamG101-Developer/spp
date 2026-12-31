#include "test_macros.hpp"

import spp.asts.boolean_literal_ast;
import spp.asts.convention_ast;
import spp.asts.float_literal_ast;
import spp.asts.gen_expression_ast;
import spp.asts.gen_with_expression_ast;
import spp.asts.identifier_ast;
import spp.asts.integer_literal_ast;
import spp.asts.loop_control_flow_statement_ast;
import spp.lex.tokens;
import spp.parse.parser_spp;
import spp.utils.ptr;

// An ast ends where it was written to: an error can be raised at it, or a type positioned at it, after it is lowered
// ("gen with" into a loop), so lowering leaves its parts in place.

namespace {
  using spp::asts::GenExpressionAst;
  using spp::asts::GenWithExpressionAst;
  using spp::asts::IdentifierAst;
}

TEST(TestAstPositions, test_gen_with_ends_at_its_expression) {
  const auto ast = GenWithExpressionAst(nullptr, spp::MakeUnique<IdentifierAst>(10, "value"));
  EXPECT_EQ(ast.PosEnd(), 15uz);
}

TEST(TestAstPositions, test_gen_ends_at_its_expression) {
  const auto ast = GenExpressionAst(nullptr, nullptr, spp::MakeUnique<IdentifierAst>(10, "value"));
  EXPECT_EQ(ast.PosEnd(), 15uz);
}

TEST(TestAstPositions, test_gen_without_an_expression_ends_at_its_keyword) {
  const auto ast = GenExpressionAst(nullptr, nullptr, nullptr);
  EXPECT_EQ(ast.PosEnd(), ast.TokGen.PosEnd());
}

// The parts the parser takes from the text of one token, or leaves out.

TEST(TestAstPositions, test_the_suffix_of_an_integer_is_after_its_digits) {
  const auto ast = spp::parse::ParserSpp("-12_u8").ParseLiteralInteger();
  ASSERT_NE(ast, nullptr);
  const auto start = ast->PosStart();
  EXPECT_EQ(ast->TokSign.Kind(), spp::lex::SppTokenType::TK_SUB);
  EXPECT_EQ(ast->Val.Text, "12");
  EXPECT_EQ(ast->Val.PosStart() - start, 1uz);
  EXPECT_EQ(ast->Type, "u8");
  EXPECT_EQ(ast->PosEnd() - start, 6uz);
}

TEST(TestAstPositions, test_an_integer_with_no_sign_or_suffix_has_neither) {
  const auto ast = spp::parse::ParserSpp("0x1f").ParseLiteralInteger();
  ASSERT_NE(ast, nullptr);
  EXPECT_EQ(ast->TokSign, nullptr);
  EXPECT_EQ(ast->Type, "");
  EXPECT_EQ(ast->PosEnd() - ast->PosStart(), 4uz);
}

TEST(TestAstPositions, test_the_suffix_of_a_float_is_after_its_fraction) {
  const auto ast = spp::parse::ParserSpp("1.25_f32").ParseLiteralFloat();
  ASSERT_NE(ast, nullptr);
  const auto start = ast->PosStart();
  EXPECT_EQ(ast->IntVal.Text, "1");
  EXPECT_EQ(ast->FracVal.PosStart() - start, 2uz);
  EXPECT_EQ(ast->FracVal.Text, "25");
  EXPECT_EQ(ast->PosEnd() - start, 8uz);
}

TEST(TestAstPositions, test_a_type_filled_in_does_not_move_the_end) {
  // As analysis does, for a literal written without a suffix.
  const auto integer = spp::parse::ParserSpp("12").ParseLiteralInteger();
  ASSERT_NE(integer, nullptr);
  integer->Type = integer->TypeOrDefault();
  EXPECT_EQ(integer->PosEnd() - integer->PosStart(), 2uz);
  EXPECT_EQ(integer->Clone()->PosEnd(), integer->PosEnd());

  const auto real = spp::parse::ParserSpp("1.5").ParseLiteralFloat();
  ASSERT_NE(real, nullptr);
  real->Type = real->TypeOrDefault();
  EXPECT_EQ(real->PosEnd() - real->PosStart(), 3uz);
  EXPECT_EQ(real->Clone()->PosEnd(), real->PosEnd());
}

TEST(TestAstPositions, test_each_exit_is_where_it_is_written) {
  const auto ast = spp::parse::ParserSpp("exit exit skip").ParseExitStatement();
  ASSERT_NE(ast, nullptr);
  const auto start = ast->PosStart();
  ASSERT_EQ(ast->Exits.Count, 2uz);
  EXPECT_EQ(ast->Exits.First.PosStart(), start);
  EXPECT_EQ(ast->Exits.Last.PosStart() - start, 5uz);
  EXPECT_EQ(ast->TokSkip.PosStart() - start, 10uz);
  EXPECT_EQ(ast->PosEnd() - start, 14uz);
}

TEST(TestAstPositions, test_an_exit_on_the_next_line_is_another_statement) {
  const auto ast = spp::parse::ParserSpp("exit\nexit").ParseExitStatementWithValue();
  ASSERT_NE(ast, nullptr);
  EXPECT_EQ(ast->Exits.Count, 1uz);
  EXPECT_EQ(ast->TokSkip, nullptr);
}

TEST(TestAstPositions, test_a_boolean_keeps_the_keyword_it_was) {
  const auto ast = spp::parse::ParserSpp("false").ParseLiteralBoolean();
  ASSERT_NE(ast, nullptr);
  EXPECT_EQ(ast->TokBool.Kind(), spp::lex::SppTokenType::KW_FALSE);
  EXPECT_EQ(ast->PosEnd() - ast->PosStart(), 5uz);
}
