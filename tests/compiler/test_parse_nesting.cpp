#include "test_macros_parse.hpp"
import spp.asts._all;
import std;

// Deep nesting parses in linear time. Alternatives that open alike ("(" as parentheses then as each tuple form, "a["
// as generic arguments, a slice, then an index, a type's "(" as parentheses then as a tuple) once each parsed what
// followed again, so a parse cost about 3.5x per level: 12 levels took 20-40 s, and the fuzzer's 75 unclosed "("
// would never finish. Each case here is 40 deep, and is given 5 s.

namespace {
  constexpr auto kDepth = 40;
  constexpr auto kLimit = std::chrono::seconds(5);

  auto InFunction(spp::Str const &statement) -> spp::Str {
    return "fun f() -> Void {\n  " + statement + "\n}\n";
  }

  /// Parse "code", failing the test if it takes longer than "kLimit"; the module, or null on a syntax error.
  auto ParseTimed(spp::Str const &code) -> spp::Unique<spp::asts::ModulePrototypeAst> {
    const auto start = std::chrono::steady_clock::now();
    auto ast = spp::Unique<spp::asts::ModulePrototypeAst>();
    try { ast = INJECT_CODE(code, Parse); }
    catch (spp::parse::errors::SppSyntaxError const &) {}
    EXPECT_LT(std::chrono::steady_clock::now() - start, kLimit);
    return ast;
  }

  auto Repeat(spp::Str const &part, const int times) -> spp::Str {
    auto out = spp::Str();
    for (auto i = 0; i < times; ++i) { out += part; }
    return out;
  }
}

// "((((1, 1), 2), 3), ...)": the parenthesised form parses each inner tuple, fails at its ",", and the tuple forms
// parse it again.
TEST(SppParserNesting, test_nested_tuple_literals) {
  auto tuple = spp::Str("1");
  for (auto i = 1; i <= kDepth; ++i) { tuple = "(" + tuple + ", " + std::to_string(i) + ")"; }
  const auto ast = ParseTimed(InFunction("let a = " + tuple));
  ASSERT_NE(ast, nullptr);
  EXPECT_NE(spp_test::PrintedBody(*ast).find(tuple), spp::Str::npos);
}

// "a[a[a[0]]]": tried as generic arguments, a slice, then an index.
TEST(SppParserNesting, test_nested_index) {
  const auto ast = ParseTimed(InFunction("let b = " + Repeat("a[", kDepth) + "0" + Repeat("]", kDepth)));
  EXPECT_NE(ast, nullptr);
}

// "(((A, B), B), B)": tried as a parenthesised type, then as each tuple type. Each level is kept, written long.
TEST(SppParserNesting, test_nested_tuple_types) {
  auto type = spp::Str("A");
  for (auto i = 0; i < kDepth; ++i) { type = "(" + type + ", B)"; }
  const auto ast = ParseTimed(InFunction("let b: " + type + " = x"));
  ASSERT_NE(ast, nullptr);
  const auto text = spp_test::PrintedBody(*ast);
  auto levels = 0;
  for (auto at = text.find("std::tuple::Tup["); at != spp::Str::npos; at = text.find("std::tuple::Tup[", at + 1)) {
    ++levels;
  }
  EXPECT_EQ(levels, kDepth);
  EXPECT_NE(text.find("let b: std::tuple::Tup["), spp::Str::npos);
}

// The fuzzer's input: unclosed "(" after a call, each level failing every alternative.
TEST(SppParserNesting, test_unclosed_parentheses_fail_fast) {
  EXPECT_EQ(ParseTimed(InFunction("let a = 1" + Repeat("(", kDepth) + " 2=")), nullptr);
}

// Unclosed "[" after an identifier, each level failing every alternative.
TEST(SppParserNesting, test_unclosed_index_fails_fast) {
  EXPECT_EQ(ParseTimed(InFunction("let b = " + Repeat("a[", kDepth) + " 2=")), nullptr);
}
