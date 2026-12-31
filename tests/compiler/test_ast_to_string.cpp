#include "test_macros.hpp"
#include "test_print.hpp"

import spp.asts._all;
import spp.parse.parser_spp;
import std;

// An AST prints source that parses back to itself: printed once, parsed again and printed again, the text is the
// same. Each case is a printer that once dropped a token or glued two together; "fragment" is the part it got wrong.

namespace {
  template <typename Method>
  auto Printed(spp::Str const &code, Method method) -> spp::Str {
    auto parser = spp::parse::ParserSpp(code);
    const auto ast = (parser.*method)();
    EXPECT_NE(ast, nullptr) << "\"" << code << "\" did not parse";
    return ast != nullptr ? ast->ToString() : spp::Str();
  }

  template <typename Method>
  auto ExpectRoundTrip(spp::Str const &code, Method method, spp::Str const &fragment) -> void {
    const auto once = Printed(code, method);
    EXPECT_NE(once.find(fragment), spp::Str::npos) << "\"" << fragment << "\" not in \"" << once << "\"";
    EXPECT_EQ(Printed(once, method), once);
  }

  constexpr auto kExpr = &spp::parse::ParserSpp::ParseExpression;
}

// The convention was dropped, and "mut" and the alias were glued to the name.
TEST(AstToString, test_case_pattern_single_identifier) {
  ExpectRoundTrip(
    "case x of {\n  is Foo(&a, mut b as c) { 1 }\n}", kExpr, "Foo(&a, mut b as c)");
}

// The braces around the branches were dropped.
TEST(AstToString, test_case_of_braces) {
  ExpectRoundTrip("case x of {\n  == 1 { a }\n  else { b }\n}", kExpr, "case x of {\n");
}

// "is" was glued to both sides.
TEST(AstToString, test_is_expression) {
  ExpectRoundTrip("case x is Some(v) { 1 }", kExpr, "Some(v)");
  ExpectRoundTrip("case x of {\n  is Some(v) and flag { 1 }\n}", kExpr, "is Some(v) and flag");
}

// The lower bound was glued to "to", and no upper bound left a trailing space.
TEST(AstToString, test_slice_bounds) {
  ExpectRoundTrip("a[i to j]", kExpr, "[i to j]");
  ExpectRoundTrip("a[i to]", kExpr, "[i to]");
  ExpectRoundTrip("a[to j]", kExpr, "[to j]");
}

// The parameters were glued to "caps", and a closure without "cor" printed the "fun" its constructor fills in.
TEST(AstToString, test_closure_parameters_and_captures) {
  ExpectRoundTrip("|a: S32 caps x| a", kExpr, "|a: S32 caps x|");
  ExpectRoundTrip("|caps x| x", kExpr, "|caps x|");
  EXPECT_EQ(Printed("|a: S32| a", kExpr).find("fun"), spp::Str::npos);
  ExpectRoundTrip("cor |a: S32| a", kExpr, "cor |a: S32|");
}

// A one-element tuple lost its trailing comma, printing as a parenthesised expression.
TEST(AstToString, test_one_element_tuple) {
  ExpectRoundTrip("(1,)", kExpr, "(1,)");
  ExpectRoundTrip("(1, 2)", kExpr, "(1, 2)");
}

// The convention came after the unpack.
TEST(AstToString, test_positional_argument_convention_then_unpack) {
  ExpectRoundTrip("f(&..xs)", kExpr, "(&..xs)");
}

// The "of" and "true" it was given, to be a pattern match, were printed.
TEST(AstToString, test_a_case_with_no_of) {
  ExpectRoundTrip("case a { f() } else { g() }", &spp::parse::ParserSpp::ParseStatement, "case a {");
}

// What the checks below take for the same source, and that they see a part left out.
TEST(AstToString, test_the_tokens_compared) {
  using spp_test::TokensOf;
  EXPECT_EQ(TokensOf("let x = a + b * c"), TokensOf("let x = (a + (b * c))"));
  EXPECT_EQ(TokensOf("f(a, b,)"), TokensOf("f(a, b)"));
  EXPECT_EQ(
    TokensOf("case x is P(a) { 1 } else case y { 2 }"),
    TokensOf("case x of { is P(a) { 1 } else { case y { 2 } } }"));
  for (auto const &[one, other] : spp::Vec<spp::Pair<spp::Str, spp::Str>>{
         {"let mut x = 1", "let x = 1"}, {"exit exit", "exit"}, {"P(val as x)", "P(val)"}, {"&mut a", "&a"},
         {"f((a, b))", "f(a, b)"}, {"f()", "f"}, {"(a,)", "(a, b)"}, {"{ a }", "a"}, {"a ..", "a"}}) {
    EXPECT_NE(TokensOf(one), TokensOf(other)) << one << " | " << other;
  }
}

// Every part of the std that prints. The snippets of "test_parse.cpp" are checked the same way, one by one.
TEST(AstToString, test_the_std_prints_as_it_is_written) {
  EnsureTempProject();
  auto files = 0;
  for (auto const &entry : std::filesystem::recursive_directory_iterator("../../tests/test_outputs/vcs/std/src")) {
    if (entry.path().extension() != ".spp") { continue; }
    auto in = std::ifstream(entry.path(), std::ios::binary);
    const auto code = spp::Str(std::istreambuf_iterator(in), {});
    for (auto const &problem : spp_test::PrintProblems(code)) {
      ADD_FAILURE() << entry.path().string() << " " << problem;
    }
    ++files;
  }
  EXPECT_GT(files, 50);
}
