#pragma once
#include <gtest/gtest.h>
#include <spp/macros.hpp>
#include "test_boot.hpp"

// Named by the "SHOULD_FAIL_SEMANTIC" macros below, so every test file needs it. The parser and lexer are not here:
// only the syntactic macros use them, only one test file uses those, and importing them here made the other ~120
// translation units build the parser to run a semantic test. See "test_macros_parse.hpp".
import spp.analyse.errors.semantic_error;
import spp.utils.types;

// gtest takes beman's optional for a container (it has begin and end) and
// fails to print it; this prints it as std::optional would be.
namespace beman::optional {
  template <typename T>
  auto PrintTo(optional<T> const &x, std::ostream *os) -> void {
    if (x.has_value()) { *os << ::testing::PrintToString(*x); }
    else { *os << "Nullopt"; }
  }
}

namespace spp_test {
  /// The error formatter colours its output; strip the escapes
  /// so a block can be read as plain text.
  inline auto StripAnsi(spp::Str const &s) -> spp::Str {
    auto out = spp::Str();
    out.reserve(s.size());
    for (auto i = 0uz; i < s.size(); ++i) {
      if (s[i] == '\x1b' and i + 1 < s.size() and s[i + 1] == '[') {
        while (i < s.size() and s[i] != 'm') { ++i; }
        continue;
      }
      out += s[i];
    }
    return out;
  }

  /// The text a block's carets underline: the characters of its
  /// quoted source line that sit above a "^". The source row is
  /// "N | code" and the caret row below it lines up column for
  /// column. Empty when the block quotes no source.
  inline auto Underlined(spp::Str const &block) -> spp::Str {
    auto lines = spp::Vec<spp::Str>();
    for (auto start = 0uz; start <= block.size();) {
      const auto end = block.find('\n', start);
      lines.push_back(block.substr(start, end == std::string::npos ? std::string::npos : end - start));
      if (end == std::string::npos) { break; }
      start = end + 1;
    }
    for (auto i = 0uz; i + 1 < lines.size(); ++i) {
      auto const &code = lines[i];
      auto const &carets = lines[i + 1];
      const auto bar = code.find(" | ");
      if (bar == std::string::npos or carets.find('^') == std::string::npos) { continue; }
      const auto number = code.substr(0, bar);
      if (number.find_first_not_of(' ') == std::string::npos
        or number.find_first_not_of(" 0123456789") != std::string::npos) { continue; }
      auto out = spp::Str();
      for (auto c = 0uz; c < carets.size() and c < code.size(); ++c) {
        if (carets[c] == '^') { out += code[c]; }
      }
      return out;
    }
    return {};
  }

  /// Check where a raised error points. No block may show generated
  /// code or the end of the file, and every primary ("Error in")
  /// block must be in the test's own "main.spp". Overload
  /// candidates listed under the error are only checked for an
  /// ast with no position: they point at the candidates'
  /// definitions, wherever those are. With
  /// "underline" set, the first primary block must underline
  /// exactly that text; with "context_underline" set, the first
  /// context block must.
  template <typename Messages>
  auto CheckErrorLocations(
    Messages const &messages, char const *underline, char const *context_underline = nullptr) -> void {
    auto primary_seen = false;
    auto context_seen = false;
    for (auto const &raw : messages) {
      const auto block = StripAnsi(spp::Str(raw));

      // A block no file holds is written out instead of quoted ("ErrorFormatter::WithoutSource"), candidates' too: each
      // ast an error names should have a position.
      EXPECT_EQ(block.find("In generated code: "), std::string::npos)
        << "An error block shows an ast with no position:\n" << block;

      // A candidate's own error (under "no valid signatures") points at that candidate, in whatever file it is in, but
      // never past the end of a file: a block formatted against the wrong file's text lands there.
      if (block.starts_with("-----")) {
        EXPECT_EQ(block.find("at the end of the file"), std::string::npos)
          << "A candidate's error block points past the end of a file:\n" << block;
        continue;
      }
      const auto is_error = block.find("Error in file '") != std::string::npos;
      const auto is_context = block.find("Context from file '") != std::string::npos;
      if (not is_error and not is_context) { continue; }

      EXPECT_EQ(block.find("<generated code>"), std::string::npos)
        << "An error block points at generated code:\n" << block;
      EXPECT_EQ(block.find("<end of file>"), std::string::npos)
        << "An error block points past the end of the file:\n" << block;
      EXPECT_EQ(block.find("in the prelude"), std::string::npos)
        << "An error block points into the prelude:\n" << block;
      if (not is_error) {
        if (context_underline != nullptr and not context_seen) {
          EXPECT_EQ(Underlined(block), spp::Str(context_underline))
            << "The context block underlines the wrong code:\n" << block;
        }
        context_seen = true;
        continue;
      }

      const auto q1 = block.find('\'');
      const auto q2 = block.find('\'', q1 + 1);
      // By path components, as the separator is "\\" on Windows. The ":line:col" suffix comes off first.
      auto quoted_path = block.substr(q1 + 1, q2 - q1 - 1);
      for (auto i = 0; i < 2; ++i) {
        const auto colon = quoted_path.rfind(':');
        if (colon == std::string::npos or colon + 1 == quoted_path.size()) { break; }
        if (quoted_path.find_first_not_of("0123456789", colon + 1) != std::string::npos) { break; }
        quoted_path.resize(colon);
      }
      const auto path = spp::Path(quoted_path);
      EXPECT_TRUE(path.filename() == "main.spp" and path.parent_path().filename() == "src")
        << "An error block points outside the test's own source:\n" << block;
      if (underline != nullptr and not primary_seen) {
        EXPECT_EQ(Underlined(block), spp::Str(underline))
          << "The error block underlines the wrong code:\n" << block;
      }
      primary_seen = true;
    }
    if (underline != nullptr and not primary_seen) {
      ADD_FAILURE() << "The error has no primary block to check the underline of.";
    }
    if (context_underline != nullptr and not context_seen) {
      ADD_FAILURE() << "The error has no context block to check the underline of.";
    }
  }

  /// Compile "code", expect it to raise "E", and check where the
  /// error points (see "CheckErrorLocations").
  template <typename E>
  auto ExpectSemanticError(
    spp::Str code, const bool add_main, char const *error_name, char const *underline,
    char const *context_underline = nullptr) -> void {
    try {
      build_temp_project(std::move(code), add_main);
    }
    catch (E const &e) {
      CheckErrorLocations(e.Blocks(), underline, context_underline);
      return;
    }
    catch (std::exception const &e) {
      ADD_FAILURE() << "Expected " << error_name << ", but a different error was thrown:\n" << e.what();
      return;
    }
    ADD_FAILURE() << "Expected " << error_name << ", but nothing was thrown.";
  }
}

#define SPP_TEST_SHOULD_PASS_SEMANTIC(group, name, code) \
    TEST(group, name) {                                  \
        build_temp_project(code);                        \
    }

#define SPP_TEST_SHOULD_PASS_SEMANTIC_NO_MAIN(group, name, code) \
    TEST(group, name) {                                          \
        build_temp_project(code, false);                         \
    }

#define SPP_TEST_SHOULD_FAIL_SEMANTIC(group, name, error, code)                                   \
    TEST(group, name) {                                                                           \
        spp_test::ExpectSemanticError<spp::analyse::errors::error>(code, true, #error, nullptr); \
    }

#define SPP_TEST_SHOULD_FAIL_SEMANTIC_NO_MAIN(group, name, error, code)                            \
    TEST(group, name) {                                                                            \
        spp_test::ExpectSemanticError<spp::analyse::errors::error>(code, false, #error, nullptr); \
    }

#define SPP_TEST_SHOULD_FAIL_SEMANTIC_AT(group, name, error, underline, code)                       \
    TEST(group, name) {                                                                             \
        spp_test::ExpectSemanticError<spp::analyse::errors::error>(code, true, #error, underline); \
    }

#define SPP_TEST_SHOULD_FAIL_SEMANTIC_CONTEXT_AT(group, name, error, context_underline, code)                     \
    TEST(group, name) {                                                                                         \
        spp_test::ExpectSemanticError<spp::analyse::errors::error>(code, true, #error, nullptr, context_underline); \
    }

#define SPP_TEST_CMP_VALUES(group, name, code, ...)                                      \
    TEST(group, name) {                                                                  \
        const auto actual = build_temp_project(code);                                    \
        for (auto const &[key, expected] : spp::Map<spp::Str, spp::Str>{__VA_ARGS__}) {  \
            const auto it = actual.find(key);                                            \
            if (it == actual.end()) {                                                    \
                ADD_FAILURE() << "no compile-time constant named '" << key << "'";       \
                continue;                                                                \
            }                                                                            \
            EXPECT_EQ(it->second, expected) << "compile-time constant '" << key << "'";  \
        }                                                                                \
    }
