#include "test_macros.hpp"

import spp.asts.identifier_ast;
import spp.asts.module_prototype_ast;
import spp.lex.lexer;
import spp.lex.tokens;
import spp.parse.parser_spp;
import spp.parse.errors.parser_error;
import spp.utils.error_formatter;

// Where a position is in its file: the line and column debug info and errors give it. A line is counted as the
// author's editor counts it, so a newline inside a string literal (a character token, not a line feed) ends one too.

namespace {
  using spp::utils::errors::ErrorFormatter;

  auto FormatterFor(spp::Str const &code) -> spp::Unique<ErrorFormatter> {
    return ErrorFormatter::ForFile(code, "positions.spp");
  }
}

TEST(TestSourcePositions, test_line_and_column_of_an_offset) {
  const auto code = spp::Str("let x = 1\n  let y = 2\n");
  const auto file = FormatterFor(code);
  const auto at = file->LineColOf(file->PositionOf(code.find("y")));
  ASSERT_TRUE(at.has_value());
  EXPECT_EQ(at->Line, 2uz);
  EXPECT_EQ(at->Column, 7uz);
}

TEST(TestSourcePositions, test_a_line_after_a_multi_line_string) {
  const auto code = spp::Str("let s = \"a\nb\"\nlet z = 1\n");
  const auto file = FormatterFor(code);
  const auto offset = code.find("z");
  const auto at = file->LineColOf(file->PositionOf(offset));
  ASSERT_TRUE(at.has_value());
  EXPECT_EQ(at->Line, 3uz);
  EXPECT_EQ(at->Column, 5uz);

  // An error quotes the same line, the string's second line no part of it.
  const auto z = spp::asts::IdentifierAst(file->PositionOf(offset), "z");
  const auto quoted = file->ErrorAst(z, "", "here");
  EXPECT_NE(quoted.find("on line 3"), spp::Str::npos) << quoted;
  EXPECT_NE(quoted.find("'positions.spp:3:5'"), spp::Str::npos) << quoted;
  EXPECT_NE(quoted.find("let z = 1"), spp::Str::npos) << quoted;
  EXPECT_EQ(quoted.find("b\""), spp::Str::npos) << quoted;
}

TEST(TestSourcePositions, test_a_position_inside_a_multi_line_string) {
  const auto code = spp::Str("let s = \"a\nbc\"\n");
  const auto file = FormatterFor(code);
  const auto at = file->LineColOf(file->PositionOf(code.find("c")));
  ASSERT_TRUE(at.has_value());
  EXPECT_EQ(at->Line, 2uz);
  EXPECT_EQ(at->Column, 2uz);
}

TEST(TestSourcePositions, test_the_whole_file_ends_on_its_last_line) {
  // Zero-based, as an editor counts: after a trailing newline, the empty line it starts is the last.
  EXPECT_EQ(FormatterFor("let a = 1\nlet b = 2\n")->SpanOfWholeFile().EndLine, 2uz);
  EXPECT_EQ(FormatterFor("let a = 1\nlet b = 2")->SpanOfWholeFile().EndLine, 1uz);
  EXPECT_EQ(FormatterFor("")->SpanOfWholeFile().EndLine, 0uz);
}

TEST(TestSourcePositions, test_the_end_of_the_file_is_a_place_in_it) {
  const auto code = spp::Str("let a = 1");
  const auto file = FormatterFor(code);
  EXPECT_TRUE(file->IsEndOfFile(file->PositionOf(code.length())));
  EXPECT_FALSE(file->IsEndOfFile(file->PositionOf(code.length() - 1)));
  const auto at = file->LineColOf(file->PositionOf(code.length()));
  ASSERT_TRUE(at.has_value());
  EXPECT_EQ(at->Line, 1uz);
  EXPECT_EQ(at->Column, 10uz);
}

TEST(TestSourcePositions, test_no_line_outside_the_file) {
  // Generated code, code the compiler parses for itself, and the position after the end.
  const auto code = spp::Str("let a = 1\n");
  const auto file = FormatterFor(code);
  EXPECT_TRUE(file->LineColOf(file->PositionOf(0)).has_value());
  EXPECT_FALSE(file->LineColOf(0uz).has_value());
  EXPECT_FALSE(file->LineColOf(3uz).has_value());
  EXPECT_FALSE(file->LineColOf(file->PositionOf(code.length() + 1)).has_value());
}

TEST(TestSourcePositions, test_files_side_by_side_own_their_ends) {
  // Each file's range follows the last one's, and the end of a file is its own, not the next file's start.
  const auto first = FormatterFor("ab");
  const auto empty = FormatterFor("");
  const auto last = FormatterFor("c");
  EXPECT_EQ(ErrorFormatter::Owning(first->PositionOf(0)), first.get());
  EXPECT_EQ(ErrorFormatter::Owning(first->PositionOf(2)), first.get());
  EXPECT_EQ(ErrorFormatter::Owning(empty->PositionOf(0)), empty.get());
  EXPECT_EQ(ErrorFormatter::Owning(last->PositionOf(0)), last.get());
  EXPECT_EQ(first->PositionOf(3), empty->PositionOf(0));
  EXPECT_EQ(empty->PositionOf(1), last->PositionOf(0));
}

TEST(TestSourcePositions, test_double_hash_is_a_line_comment) {
  // "##" was a block comment, whose newlines the lexer dropped; it is now a line comment like any "#".
  const auto code = spp::Str("## not code\nlet y = 1\n");
  const auto file = FormatterFor(code);
  const auto at = file->LineColOf(file->PositionOf(code.find("y")));
  ASSERT_TRUE(at.has_value());
  EXPECT_EQ(at->Line, 2uz);
  EXPECT_EQ(spp::lex::Lexer(code).Lex().front().Type, spp::lex::SppTokenType::KW_LET) << "the comment was lexed";
}

TEST(TestSourcePositions, test_an_ast_over_several_lines_is_underlined_to_the_end_of_its_first) {
  // Not its comment: the ast's own text on the line ends before it.
  const auto code = spp::Str("f(a, # why\n  b)\n");
  const auto file = FormatterFor(code);
  const auto quoted = spp_test::StripAnsi(file->ErrorRawPos(file->PositionOf(0), code.find(")") + 1, "", "here"));
  EXPECT_NE(quoted.find("1 | f(a, # why\n"), spp::Str::npos) << quoted;
  EXPECT_NE(quoted.find("| ^^^^ <- here"), spp::Str::npos) << quoted;
}

TEST(TestSourcePositions, test_a_hash_in_a_string_ends_no_underline) {
  const auto code = spp::Str("f(\"#\", # why\n  b)\n");
  const auto file = FormatterFor(code);
  const auto quoted = spp_test::StripAnsi(file->ErrorRawPos(file->PositionOf(0), code.find(")") + 1, "", "here"));
  EXPECT_NE(quoted.find("| ^^^^^^ <- here"), spp::Str::npos) << quoted;
}

TEST(TestSourcePositions, test_a_long_ast_has_its_first_word_underlined) {
  const auto code = "fun f() -> Void { " + spp::Str(1000, ' ') + "}\n";
  const auto file = FormatterFor(code);
  const auto quoted = spp_test::StripAnsi(file->ErrorRawPos(file->PositionOf(0), code.length() - 1, "", "here"));
  EXPECT_NE(quoted.find("| ^^^ <- here"), spp::Str::npos) << quoted;
}

TEST(TestSourcePositions, test_a_snippet_that_does_not_parse_is_quoted) {
  // Code the compiler writes for itself has no file, but its text is still shown.
  auto text = spp::Str();
  try { static_cast<void>(spp::parse::ParserSpp("fun = 1").Parse()); }
  catch (spp::parse::errors::SppSyntaxError const &e) { text = spp_test::StripAnsi(e.what()); }
  EXPECT_NE(text.find("<temp>"), spp::Str::npos) << text;
  EXPECT_NE(text.find("1 | fun = 1\n"), spp::Str::npos) << text;
}
