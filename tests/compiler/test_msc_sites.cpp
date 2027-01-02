#include "test_macros.hpp"

import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.asts.identifier_ast;
import spp.asts.site;
import spp.lex.tokens;
import spp.utils.error_formatter;

// "Site", where an error points: a node, or a token, which is no node.

using spp::asts::IdentifierAst;
using spp::asts::Site;
using spp::lex::SppTokenType;
using spp::lex::Token;
using spp::utils::errors::ErrorFormatter;

TEST(TestSites, test_a_default_site_is_absent) {
  EXPECT_TRUE(Site() == nullptr);
  EXPECT_TRUE(Site(nullptr) == nullptr);
  EXPECT_TRUE(Site(Token()) == nullptr);
  EXPECT_TRUE(Site(static_cast<spp::asts::Ast const*>(nullptr)) == nullptr);
  EXPECT_EQ(ErrorFormatter::Owning(Site()), nullptr);
}

TEST(TestSites, test_a_node_is_kept_as_itself) {
  const auto name = IdentifierAst(7, "abc");
  const auto site = Site(name);
  EXPECT_TRUE(site != nullptr);
  EXPECT_EQ(site.Node, &name);
  EXPECT_EQ(site.PosStart(), 7uz);
  EXPECT_EQ(site.PosEnd(), 10uz);
  EXPECT_EQ(site.ToString(), "abc");
}

TEST(TestSites, test_a_token_is_no_node) {
  const auto site = Site(Token::Written(SppTokenType::KW_LOOP, 7));
  EXPECT_TRUE(site != nullptr);
  EXPECT_EQ(site.Node, nullptr);
  EXPECT_EQ(site.PosStart(), 7uz);
  EXPECT_EQ(site.PosEnd(), 11uz);
  EXPECT_EQ(site.ToString(), "loop");
}

TEST(TestSites, test_sites_are_equal_by_node_or_by_token) {
  const auto name = IdentifierAst(7, "abc");
  const auto same_text = IdentifierAst(7, "abc");
  EXPECT_TRUE(Site(name) == Site(name));
  EXPECT_FALSE(Site(name) == Site(same_text));
  EXPECT_TRUE(Site(Token(SppTokenType::KW_LOOP, 7)) == Site(Token(SppTokenType::KW_LOOP, 7)));
  EXPECT_FALSE(Site(Token(SppTokenType::KW_LOOP, 7)) == Site(Token(SppTokenType::KW_LOOP, 8)));
  EXPECT_FALSE(Site(Token(SppTokenType::KW_LOOP, 7)) == Site(Token(SppTokenType::KW_CASE, 7)));
}

TEST(TestSites, test_an_error_at_a_token_quotes_its_line) {
  const auto file = ErrorFormatter::ForFile("fun f() { }\nret x\n", "site.spp");
  const auto fun = Token::Written(SppTokenType::KW_FUN, file->PositionOf(0));
  const auto ret = Token::Written(SppTokenType::KW_RET, file->PositionOf(12));
  try {
    spp::Raise<spp::analyse::errors::SppCoroutineContainsReturnStatementError>(
      [&] { return spp::MakeErrArgs(fun, ret); });
  }
  catch (spp::analyse::errors::SemanticError const &error) {
    const auto text = spp_test::StripAnsi(error.what());
    EXPECT_NE(text.find("site.spp:1:1"), spp::Str::npos) << text;
    EXPECT_NE(text.find("site.spp:2:1"), spp::Str::npos) << text;
    EXPECT_NE(text.find("^^^ <-"), spp::Str::npos) << text;
    return;
  }
  FAIL() << "nothing was raised";
}

TEST(TestSites, test_a_token_no_file_holds_is_written_out) {
  const auto text = spp_test::StripAnsi(ErrorFormatter::WithoutSource(Token(SppTokenType::KW_RET), "here"));
  EXPECT_NE(text.find("ret <- here"), spp::Str::npos) << text;
}
