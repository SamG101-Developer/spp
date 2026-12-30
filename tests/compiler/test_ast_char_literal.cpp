#include "test_macros.hpp"

import spp.asts.char_literal_ast;
import spp.lex.lexer;
import spp.parse.parser_spp;

namespace {
  auto ParseChar(spp::Str const &code) -> spp::Unique<spp::asts::CharLiteralAst> {
    auto parser = spp::parse::ParserSpp(spp::lex::Lexer(code).Lex());
    auto ast = parser.ParseLiteralChar();
    EXPECT_NE(ast, nullptr) << code << " did not parse";
    return ast;
  }

  auto CharsEqual(spp::Str const &lhs, spp::Str const &rhs) -> bool {
    const auto a = ParseChar(lhs);
    const auto b = ParseChar(rhs);
    return a != nullptr and b != nullptr and a->Equals(*b) == spp::Ordering::equal;
  }
}

// A char literal equals another by its decoded value and byte prefix, not its spelling.
TEST(CharLiteralAst, test_equals_by_decoded_value) {
  EXPECT_TRUE(CharsEqual(R"('A')", R"('\x41')"));
  EXPECT_TRUE(CharsEqual(R"('\n')", R"('\x0a')"));
  EXPECT_TRUE(CharsEqual(R"(b'A')", R"(b'\x41')"));
  EXPECT_FALSE(CharsEqual(R"('A')", R"('B')"));
  EXPECT_FALSE(CharsEqual(R"('A')", R"(b'A')"));
}

// One not holding a single character (rejected in analysis) decodes only its
// first, so it compares by spelling.
TEST(CharLiteralAst, test_equals_unchecked_length_by_spelling) {
  EXPECT_FALSE(CharsEqual(R"('ab')", R"('ac')"));
  EXPECT_FALSE(CharsEqual(R"('ab')", R"('a')"));
  EXPECT_TRUE(CharsEqual(R"('ab')", R"('ab')"));
}

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CharLiteralAst,
  test_valid_char_literal, R"(
  fun f() -> Void {
    let x = 'a'
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CharLiteralAst,
  test_valid_char_literal_multi_byte_unicode, R"(
  fun f() -> Void {
    let x = '€'
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CharLiteralAst,
  test_valid_char_literal_escape, R"(
  fun f() -> Void {
    let x = '\n'
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CharLiteralAst,
  test_valid_byte_prefixed_char_literal, R"(
  fun f() -> Void {
    let x = b'a'
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CharLiteralAst,
  test_invalid_byte_prefixed_char_literal_multi_byte_unicode,
  SppCharLiteralOutOfBoundsError, R"(
  fun f() -> Void {
    let x = b'€'
  }
)");

// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CharLiteralAst,
  test_invalid_char_literal_with_two_characters,
  SppCharLiteralLengthError, R"(
  fun f() -> Void {
    let c = 'ab'
  }
)");

// "\x" escapes were not decoded at all: "b'\x0b'" read as the letter "x", which std's "is_whitespace" relies on.
// FIXED
SPP_TEST_SHOULD_PASS_SEMANTIC(
  CharLiteralAst,
  test_valid_byte_literal_with_a_hex_escape, R"(
  fun f() -> Void {
    let x = b'\x0b'
  }
)");

// FIXED
SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CharLiteralAst,
  test_invalid_byte_literal_with_a_hex_escape_and_a_trailing_character,
  SppCharLiteralLengthError, R"(
  fun f() -> Void {
    let x = b'\x0bb'
  }
)");

SPP_TEST_SHOULD_PASS_SEMANTIC(
  CharLiteralAst,
  test_valid_char_literal_two_and_four_byte_unicode, R"(
  fun f() -> Void {
    let a = 'é'
    let b = '😀'
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  CharLiteralAst,
  test_invalid_empty_char_literal,
  SppCharLiteralLengthError, R"(
  fun f() -> Void {
    let a = ''
  }
)");
