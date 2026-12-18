#include "test_macros.hpp"

import spp.asts.string_literal_ast;
import spp.lex.lexer;
import spp.parse.parser_spp;

namespace {
  auto ParseString(spp::Str const &code) -> spp::Unique<spp::asts::StringLiteralAst> {
    auto parser = spp::parse::ParserSpp(spp::lex::Lexer(code).Lex());
    auto ast = parser.ParseLiteralString();
    EXPECT_NE(ast, nullptr) << code << " did not parse";
    return ast;
  }

  auto StringsEqual(spp::Str const &lhs, spp::Str const &rhs) -> bool {
    const auto a = ParseString(lhs);
    const auto b = ParseString(rhs);
    return a != nullptr and b != nullptr and a->Equals(*b) == spp::Ordering::equal;
  }
}

// A string literal equals another by its decoded bytes and byte prefix, not its spelling.
TEST(StringLiteralAst, test_equals_by_decoded_value) {
  EXPECT_TRUE(StringsEqual(R"("A")", R"("\x41")"));
  EXPECT_TRUE(StringsEqual(R"("a\nb")", R"("a\x0ab")"));
  EXPECT_TRUE(StringsEqual(R"(b"A")", R"(b"\x41")"));
  EXPECT_FALSE(StringsEqual(R"("A")", R"("B")"));
  EXPECT_FALSE(StringsEqual(R"("A")", R"(b"A")"));
}

SPP_TEST_SHOULD_PASS_SEMANTIC(
  StringLiteralAst,
  test_valid_string_literal, R"(
  fun f() -> Void {
    let x = "hello"
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  StringLiteralAst,
  test_valid_string_literal_with_escapes, R"(
  fun f() -> Void {
    let x = "hello\nworld\t!"
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  StringLiteralAst,
  test_valid_string_literal_multi_byte_unicode, R"(
  fun f() -> Void {
    let x = "héllo wörld €"
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  StringLiteralAst,
  test_valid_byte_prefixed_string_literal, R"(
  fun f() -> Void {
    let x = b"hello"
  }
)");
