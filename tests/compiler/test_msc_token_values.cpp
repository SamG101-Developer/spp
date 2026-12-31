#include "test_macros.hpp"

import spp.lex.lexer;
import spp.lex.tokens;
import magic_enum;

// "Token" and "Lexeme", the values a parsed token becomes.

using spp::lex::Lexeme;
using spp::lex::SppTokenType;
using spp::lex::Token;

TEST(TestTokenValues, test_a_default_token_is_absent) {
  EXPECT_TRUE(Token() == nullptr);
  EXPECT_TRUE(Token(nullptr) == nullptr);
  EXPECT_FALSE(static_cast<bool>(Token()));
  EXPECT_EQ(Token().Kind(), SppTokenType::SP_NO_TOK);
  EXPECT_EQ(Token().PosStart(), 0uz);
  EXPECT_EQ(Token().PosEnd(), 0uz);
}

TEST(TestTokenValues, test_a_token_at_position_0_is_present) {
  const auto token = Token(SppTokenType::KW_FUN);
  EXPECT_TRUE(token != nullptr);
  EXPECT_TRUE(static_cast<bool>(token));
  EXPECT_EQ(token.PosStart(), 0uz);
  EXPECT_EQ(token.PosEnd(), 3uz);
}

TEST(TestTokenValues, test_a_token_can_be_made_absent) {
  auto token = Token(SppTokenType::KW_FUN, 5);
  token = nullptr;
  EXPECT_TRUE(token == nullptr);
}

TEST(TestTokenValues, test_an_absent_token_is_made_up_where_one_is_needed) {
  const auto made = Token().Or(SppTokenType::KW_MUT);
  EXPECT_EQ(made.Kind(), SppTokenType::KW_MUT);
  EXPECT_FALSE(made.IsWritten());
  EXPECT_EQ(Token().Or(SppTokenType::KW_RET, 9).PosStart(), 9uz);
  const auto written = Token::Written(SppTokenType::TK_BORROW, 7).Or(SppTokenType::KW_MUT);
  EXPECT_EQ(written.Kind(), SppTokenType::TK_BORROW);
  EXPECT_EQ(written.PosStart(), 7uz);
  EXPECT_TRUE(written.IsWritten());
}

TEST(TestTokenValues, test_every_kind_reads_back) {
  // The kind has 7 bits, beside a position that has the other bits set.
  constexpr auto pos = (1uz << 56) - 1;
  for (const auto kind : magic_enum::enum_values<SppTokenType>()) {
    const auto token = Token(kind, pos);
    EXPECT_EQ(token.Kind(), kind);
    EXPECT_EQ(token.PosStart(), pos);
    EXPECT_FALSE(token.IsWritten());
    EXPECT_EQ(token.Text(), spp::lex::TokToString(kind));
  }
}

TEST(TestTokenValues, test_a_written_token_differs_only_in_that) {
  const auto written = Token::Written(SppTokenType::TK_BIT_SHL_ASSIGN, 40);
  EXPECT_TRUE(written.IsWritten());
  EXPECT_EQ(written.Kind(), SppTokenType::TK_BIT_SHL_ASSIGN);
  EXPECT_EQ(written.PosStart(), 40uz);
  EXPECT_EQ(written.PosEnd(), 43uz);
}

TEST(TestTokenValues, test_every_spelling_lexes_to_one_token_as_long) {
  // What lets a token go without its text: it is written as its kind is spelled.
  for (const auto kind : magic_enum::enum_values<SppTokenType>()) {
    const auto spelling = spp::lex::TokToString(kind);
    if (spelling.empty() or kind == SppTokenType::TK_NEWLINE) { continue; }
    const auto tokens = spp::lex::Lexer(spelling).Lex();
    ASSERT_EQ(tokens.size(), 2uz) << spelling;
    EXPECT_EQ(tokens.front().Length, spelling.length()) << spelling;
    EXPECT_EQ(spp::lex::TokToString(tokens.front().Type), spelling);
  }
}

TEST(TestTokenValues, test_a_lexeme_is_absent_without_text) {
  EXPECT_TRUE(Lexeme() == nullptr);
  EXPECT_TRUE(Lexeme(nullptr) == nullptr);
  const auto name = Lexeme(7, "abc");
  EXPECT_TRUE(name != nullptr);
  EXPECT_EQ(name.PosStart(), 7uz);
  EXPECT_EQ(name.PosEnd(), 10uz);
}
