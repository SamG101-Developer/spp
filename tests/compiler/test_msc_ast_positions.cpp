#include "test_macros.hpp"

import spp.asts.convention_ast;
import spp.asts.gen_expression_ast;
import spp.asts.gen_with_expression_ast;
import spp.asts.identifier_ast;
import spp.asts.token_ast;
import spp.utils.ptr;

// An ast ends where it was written to: an error can be raised at it, or a type positioned at it, after it is lowered
// ("gen with" into a loop), so lowering leaves its parts in place.

namespace {
  using spp::asts::GenExpressionAst;
  using spp::asts::GenWithExpressionAst;
  using spp::asts::IdentifierAst;
}

TEST(TestAstPositions, test_gen_with_ends_at_its_expression) {
  const auto ast = GenWithExpressionAst(nullptr, nullptr, spp::MakeUnique<IdentifierAst>(10, "value"));
  EXPECT_EQ(ast.PosEnd(), 15uz);
}

TEST(TestAstPositions, test_gen_ends_at_its_expression) {
  const auto ast = GenExpressionAst(nullptr, nullptr, spp::MakeUnique<IdentifierAst>(10, "value"));
  EXPECT_EQ(ast.PosEnd(), 15uz);
}

TEST(TestAstPositions, test_gen_without_an_expression_ends_at_its_keyword) {
  const auto ast = GenExpressionAst(nullptr, nullptr, nullptr);
  EXPECT_EQ(ast.PosEnd(), ast.TokGen->PosEnd());
}
