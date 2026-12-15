#include "test_macros.hpp"

import spp.asts._all;
import spp.lex.lexer;
import spp.parse.parser_spp;
import std;

// An AST prints source that parses back to itself: printed once, parsed again and printed again, the text is the
// same. Each case is a printer that once dropped a token or glued two together; "fragment" is the part it got wrong.

namespace {
  template <typename Method>
  auto Printed(spp::Str const &code, Method method) -> spp::Str {
    auto parser = spp::parse::ParserSpp(spp::lex::Lexer(code).Lex());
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

// A default value lost its " = ".
TEST(AstToString, test_class_attribute_default) {
  ExpectRoundTrip("x: S32 = 5", &spp::parse::ParserSpp::ParseClassAttribute, "x: S32 = 5");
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
