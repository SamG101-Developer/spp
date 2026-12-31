#include "test_macros.hpp"

import spp.asts.module_prototype_ast;
import spp.lex.lexer;
import spp.parse.parser_spp;
import spp.parse.errors.parser_error;
import spp.utils.error_formatter;

// Where one token ends and the next begins, and what a syntax error quotes at the edges of a file: the end of it,
// comments, line endings, and literals over several lines.

namespace {
  /// What a file holding "code" parses to, written back out, or its syntax error as plain text.
  auto Parsed(spp::Str const &code) -> spp::Str {
    using spp::utils::errors::ErrorFormatter;
    auto tokens = spp::lex::Lexer(code).Lex();
    const auto file = spp::Shared<ErrorFormatter>(ErrorFormatter::ForFile(code, "main.spp"));
    try { return spp::parse::ParserSpp(std::move(tokens), file).Parse()->ToString(); }
    catch (spp::parse::errors::SppSyntaxError const &e) { return spp_test::StripAnsi(e.what()); }
  }

  /// "Parsed" of a function with "body" on its own lines.
  auto ParsedBody(spp::Str const &body) -> spp::Str {
    return Parsed("fun f() -> Void {\n" + body + "\n}\n");
  }

  auto ExpectHas(spp::Str const &text, spp::Str const &part) -> void {
    EXPECT_NE(text.find(part), spp::Str::npos) << "no \"" << part << "\" in:\n" << text;
  }

  auto ExpectLacks(spp::Str const &text, spp::Str const &part) -> void {
    EXPECT_EQ(text.find(part), spp::Str::npos) << "\"" << part << "\" in:\n" << text;
  }
}

TEST(TestTokenBoundaries, test_an_error_on_the_first_token) {
  const auto text = Parsed("= 1\n");
  ExpectHas(text, "'main.spp:1:1'");
  ExpectHas(text, "got '='");
}

// The end of the file.

TEST(TestTokenBoundaries, test_an_error_on_the_last_line_with_no_newline_after_it) {
  const auto text = Parsed("fun f() -> Void { let x = }");
  ExpectHas(text, "'main.spp:1:27'");
  ExpectHas(text, "1 | fun f() -> Void { let x = }\n");
  ExpectHas(text, "got '}'");
}

TEST(TestTokenBoundaries, test_an_error_on_the_last_line_with_a_newline_after_it) {
  EXPECT_EQ(Parsed("fun f() -> Void { let x = }\n"), Parsed("fun f() -> Void { let x = }"));
}

TEST(TestTokenBoundaries, test_what_is_unclosed_is_reported_at_the_end_of_the_file) {
  for (auto const *code : {"fun f() -> Void {", "fun f() -> Void {\n  let x = 1\n", "fun f(  # why"}) {
    const auto text = Parsed(code);
    ExpectHas(text, "at the end of the file");
    ExpectHas(text, "got the end of the file");
    ExpectLacks(text, "in the prelude");
  }
}

TEST(TestTokenBoundaries, test_an_unclosed_string_is_reported_where_it_opens) {
  // The rest of the file is in the string, so its end says nothing of where the quote is missing.
  const auto text = ParsedBody("  let x = \"abc");
  ExpectHas(text, "This string is never closed");
  ExpectHas(text, "'main.spp:2:11'");
  ExpectHas(text, "2 |   let x = \"abc\n");
}

TEST(TestTokenBoundaries, test_an_unclosed_char_is_reported_where_it_opens) {
  const auto text = ParsedBody("  let x = 'a");
  ExpectHas(text, "This character literal is never closed");
  ExpectHas(text, "'main.spp:2:11'");
}

// The line quoted.

TEST(TestTokenBoundaries, test_an_error_on_a_line_with_a_comment) {
  // The line is quoted as it is in the file, the comment too.
  const auto text = ParsedBody("  let x = = 1  # why");
  ExpectHas(text, "'main.spp:2:11'");
  ExpectHas(text, "2 |   let x = = 1  # why\n");
}

TEST(TestTokenBoundaries, test_an_error_below_comments_counts_their_lines) {
  ExpectHas(Parsed("# one\n# two\nfun f() -> Void {\n  let = 1\n}\n"), "'main.spp:4:7'");
}

TEST(TestTokenBoundaries, test_a_crlf_file_reads_as_an_lf_one) {
  const auto text = Parsed("# one\r\nfun f() -> Void {\r\n  let x = = 1 # two\r\n}\r\n");
  EXPECT_EQ(text, Parsed("# one\nfun f() -> Void {\n  let x = = 1 # two\n}\n"));
  ExpectHas(text, "'main.spp:3:11'");
  ExpectLacks(text, "\r");
}

TEST(TestTokenBoundaries, test_an_error_after_a_string_over_two_lines) {
  const auto text = ParsedBody("  let s = \"a\nb\"\n  let = 1");
  ExpectHas(text, "'main.spp:4:7'");
  ExpectHas(text, "4 |   let = 1\n");
}

TEST(TestTokenBoundaries, test_an_error_after_text_that_is_not_ascii) {
  // The column counts characters as an editor does, so "é" is one, though it is two bytes.
  // The carets are under the "let", and not a column past it for the second byte.
  const auto text = ParsedBody("  let s = \"é\" let = 1");
  ExpectHas(text, "'main.spp:2:15'");
  ExpectHas(text, "\n  |" + spp::Str(15, ' ') + "^^^ <- ");
}

TEST(TestTokenBoundaries, test_an_error_in_the_std_quotes_its_file) {
  // The std's file is quoted for where the attribute is defined, the author's for the use of it.
  const auto text = spp_test::StripAnsi(rejected_error_message(R"(
  fun f() -> Void {
    let v = Vec[S32]()
    let x = v.length
  }
)").value_or(""));
  const auto std_file = text.find("vector.spp:");
  const auto own_file = text.find("main.spp:");
  ASSERT_NE(std_file, spp::Str::npos) << text;
  ASSERT_NE(own_file, spp::Str::npos) << text;
  EXPECT_LT(std_file, own_file) << text;
  ExpectHas(text, "!package length: USize\n");
  ExpectHas(text, "let x = v.length\n");
}

// Where tokens split.

SPP_TEST_SHOULD_PASS_SEMANTIC(
  TestTokenBoundaries, test_nested_tuple_access_is_not_a_float, R"(
  fun f() -> Void {
    let p = (1, (2, true))
    let x: S32 = p.1.0
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTokenBoundaries, test_a_space_before_the_dot_is_not_a_float, SppMemberAccessNonIndexableError, R"(
  fun f() -> Void {
    let x = 1 .5
  }
)");

SPP_TEST_SHOULD_FAIL_SEMANTIC(
  TestTokenBoundaries, test_a_space_after_the_dot_is_not_a_float, SppMemberAccessNonIndexableError, R"(
  fun f() -> Void {
    let x = 1. 5
  }
)");

TEST(TestTokenBoundaries, test_a_closure_with_no_parameters_is_two_pipes) {
  ExpectLacks(ParsedBody("  let x = || 1"), "Syntax error");
  EXPECT_EQ(ParsedBody("  let x = || 1"), ParsedBody("  let x = | | 1"));
}

TEST(TestTokenBoundaries, test_a_call_does_not_cross_a_line_break) {
  EXPECT_EQ(ParsedBody("  g(1)"), ParsedBody("  g (1)"));
  EXPECT_NE(ParsedBody("  g(1)"), ParsedBody("  g\n  (1)"));
  ExpectLacks(ParsedBody("  g\n  (1)"), "Syntax error");
}

TEST(TestTokenBoundaries, test_a_glued_token_with_a_space_in_it_is_refused) {
  for (auto const *body : {"  let x = a: :b", "  let x = 1 _u8", "  let x = a < = b"}) {
    ExpectHas(ParsedBody(body), "Syntax error");
  }
}

TEST(TestTokenBoundaries, test_a_line_break_ends_an_exit) {
  // What is on the next line is another statement.
  EXPECT_NE(ParsedBody("  exit\n  exit"), ParsedBody("  exit exit"));
  EXPECT_NE(ParsedBody("  exit\n  skip"), ParsedBody("  exit skip"));
  EXPECT_NE(ParsedBody("  exit\n  5"), ParsedBody("  exit 5"));
  for (auto const *body : {"  exit\n  exit", "  exit\n  skip", "  exit\n  5", "  exit exit 5", "  exit exit skip"}) {
    ExpectLacks(ParsedBody(body), "Syntax error");
  }
}

TEST(TestTokenBoundaries, test_a_line_break_ends_a_ret) {
  EXPECT_NE(ParsedBody("  ret\n  5"), ParsedBody("  ret 5"));
  ExpectLacks(ParsedBody("  ret\n  5"), "Syntax error");
}

TEST(TestTokenBoundaries, test_a_value_on_the_line_of_a_ret_may_run_over_more) {
  EXPECT_EQ(ParsedBody("  ret f(\n    1,\n    2)"), ParsedBody("  ret f(1, 2)"));
  EXPECT_EQ(ParsedBody("  exit 1 +\n    2"), ParsedBody("  exit 1 + 2"));
}

TEST(TestTokenBoundaries, test_a_byte_prefix_touches_its_quote) {
  ExpectLacks(ParsedBody("  let x = b\"y\""), "Syntax error");
  ExpectLacks(ParsedBody("  let x = b'y'"), "Syntax error");
  ExpectHas(ParsedBody("  let x = b \"y\""), "Syntax error");
  ExpectHas(ParsedBody("  let x = b 'y'"), "Syntax error");
}

TEST(TestTokenBoundaries, test_a_never_type_needs_a_space_before_the_equals_of_a_default) {
  // "!=" is one token.
  ExpectLacks(Parsed("fun f(x: ! = 5) -> Void { }"), "Syntax error");
  ExpectHas(Parsed("fun f(x: !=5) -> Void { }"), "got '!='");
}

TEST(TestTokenBoundaries, test_the_longest_operator_is_taken) {
  EXPECT_EQ(ParsedBody("  a<<=b"), ParsedBody("  a <<= b"));
  EXPECT_EQ(ParsedBody("  a**=b"), ParsedBody("  a **= b"));
  EXPECT_EQ(ParsedBody("  let x = a<-1"), ParsedBody("  let x = a < -1"));
  EXPECT_EQ(ParsedBody("  let x = a==-1"), ParsedBody("  let x = a == -1"));
}

// What an error names.

TEST(TestTokenBoundaries, test_an_error_names_and_underlines_the_whole_token) {
  const auto text = ParsedBody("  let foo bar = 1");
  ExpectHas(text, "got 'bar'");
  ExpectHas(text, "^^^ <- ");
  ExpectLacks(text, "^^^^");
}

TEST(TestTokenBoundaries, test_an_error_says_which_kind_of_name_was_expected) {
  ExpectHas(Parsed("fun Foo() -> Void { }"), "an identifier");
  ExpectHas(Parsed("cls foo { }"), "a type name");
}

TEST(TestTokenBoundaries, test_a_bad_number_says_what_is_wrong) {
  ExpectHas(ParsedBody("  let x = 12ab"), "'12ab' is not a number");
  ExpectHas(ParsedBody("  let x = 0b12"), "'0b12' is not a number");
  ExpectHas(ParsedBody("  let x = 0x"), "'0x' is not a number");
  ExpectHas(ParsedBody("  let x = 1_u7"), "'_u7' is not a suffix of an integer");
  ExpectHas(ParsedBody("  let x = 1_f32"), "'_f32' is not a suffix of an integer");
  ExpectHas(ParsedBody("  let x = 1.5_u8"), "'_u8' is not a suffix of a float");
}

TEST(TestTokenBoundaries, test_text_that_is_no_token_is_named_whole) {
  ExpectHas(ParsedBody("  let x = é"), "got 'é'");
  ExpectHas(ParsedBody("  let _x = 1"), "got '_x'");
}
