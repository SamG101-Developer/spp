#include "test_macros.hpp"

import spp.analyse.utils.body_facts;
import spp.asts._all;
import spp.asts.utils.ast_utils;
import spp.lex.lexer;
import spp.parse.parser_spp;

// What memory checking works out is found by a node's id. Some clones are generated without being checked again (a
// "case" passed on as a method's receiver, a fold's calls), so "AstClone" has to keep the id of every node under it:
// a fact the clone cannot find is a value never dropped. "AstDuplicate" has to give every one a new id: a fact shared
// by two nodes checked apart is the last one's.

namespace {
  using spp::analyse::utils::body_facts::FactTable;
  using spp::analyse::utils::body_facts::NodeSet;

  auto ParseCase() {
    const auto code = spp::Str("case x { loop true { f(1) } } else { 2 }");
    auto parser = spp::parse::ParserSpp(spp::lex::Lexer(code).Lex());
    auto ast = parser.ParseCaseExpression();
    EXPECT_NE(ast, nullptr);
    return ast;
  }

  /// A node of the "case", one of a branch's, and one two blocks further in.
  auto NodesOf(spp::asts::CaseExpressionAst const &ast) -> spp::Vec<spp::asts::Ast const*> {
    auto const &body = *ast.Branches.front()->Body;
    auto const *const loop = body.Members.front()->To<spp::asts::LoopConditionalExpressionAst>();
    EXPECT_NE(loop, nullptr);
    auto const *const call = loop->Body->Members.front()->To<spp::asts::PostfixExpressionAst>();
    EXPECT_NE(call, nullptr);
    return {&ast, ast.Branches.front().get(), &body, loop, loop->Body.get(), call, call->Op.get()};
  }
}

TEST(TestBodyFacts, test_clone_finds_the_facts_of_every_node) {
  const auto ast = ParseCase();
  const auto nodes = NodesOf(*ast);
  auto facts = FactTable<std::size_t>();
  auto marks = NodeSet();
  for (auto i = 0uz; i < nodes.size(); ++i) { facts.Set(*nodes[i], i); }
  marks.Mark(*nodes.back());

  const auto clone = spp::asts::AstClone(ast);
  const auto cloned = NodesOf(*clone);
  for (auto i = 0uz; i < nodes.size(); ++i) { EXPECT_EQ(facts.Of(*cloned[i]), i); }
  EXPECT_TRUE(marks.Has(*cloned.back()));
  EXPECT_FALSE(marks.Has(*cloned.front()));
}

TEST(TestBodyFacts, test_duplicate_finds_none) {
  const auto ast = ParseCase();
  const auto nodes = NodesOf(*ast);
  auto facts = FactTable<std::size_t>();
  for (auto i = 0uz; i < nodes.size(); ++i) { facts.Set(*nodes[i], i); }

  const auto duplicate = spp::asts::AstDuplicate(*ast);
  for (auto const *const node : NodesOf(*duplicate)) { EXPECT_FALSE(facts.Find(*node).has_value()); }

  // Only while it is cloning: a clone made afterwards is a clone.
  const auto clone = spp::asts::AstClone(duplicate);
  EXPECT_EQ(clone->GetNodeId(), duplicate->GetNodeId());
}

TEST(TestBodyFacts, test_set_replaces_and_edit_adds) {
  const auto ast = ParseCase();
  auto facts = FactTable<spp::Vec<int>>();
  facts.Set(*ast, {1, 2});
  facts.Set(*ast, {3});
  facts.Edit(*ast).emplace_back(4);
  EXPECT_EQ(facts.Of(*ast), (spp::Vec<int>{3, 4}));
}
