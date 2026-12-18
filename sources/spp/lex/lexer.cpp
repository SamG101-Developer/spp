module;
#include <spp/macros.hpp>

module spp.lex.lexer;
import spp.utils.strings;
import spp.utils.types;
import genex;
import magic_enum;

SPP_MOD_BEGIN
spp::lex::Lexer::Lexer(Str code, const StrView prelude)
  : _Code("\n" + std::move(code)) {
  // Add the prelude at the end so it doesn't offset line numbers from the
  // actual code. Due to the order-agnostic definition system, this is fine.
  if (not prelude.empty()) {
    _PreludeCharOffset = _Code.length();
    _Code += "\n";
    _Code += prelude;
  }
}

auto spp::lex::Lexer::Lex() -> Vec<RawToken> {
  // Define tracker variables.
  auto tokens = Vec<RawToken>();
  auto in_char = false;
  auto in_string = false;
  auto in_single_line_comment = false;
  tokens.reserve(_Code.length() + 1);

  // The keywords' spellings, from their names ("KW_CLS" is "cls"), built once.
  static const auto keywords = [] {
    auto out = Vec<Pair<Str, RawTokenType>>();
    for (auto [kw, kw_string] : magic_enum::enum_entries<RawTokenType>()) {
      if (kw_string.starts_with("KW_")) {
        out.emplace_back(
          kw_string.substr(3)
          | genex::views::transform([](auto c) { return static_cast<char>(std::tolower(c)); })
          | genex::to<Str>(), kw);
      }
    }
    return out;
  }();

  auto i = 0uz;
  while (i < _Code.length()) {
    // The first token at or past where the prelude was appended is the first
    // token that is not the author's. Taken on the way through rather than
    // worked out afterwards, because a token carries no source offset to work
    // it out from.
    if (i >= _PreludeCharOffset and _PreludeTokenIndex == Str::npos) {
      _PreludeTokenIndex = tokens.size();
    }

    const auto c = _Code[i];

    // Skip any characters in a single-line comment (except terminating newline
    // character).
    if (in_single_line_comment and c != '\n') {
      ++i;
      continue;
    }

    // Append any characters in a character literal as a character token (except
    // terminating apostrophe).
    if (in_char and c != '\'') {
      tokens.emplace_back(RawTokenType::LX_CHARACTER, Str(1, c));
      ++i;
      continue;
    }

    // Append any characters in a string literal as a character token (except
    // terminating quotation mark).
    if (in_string and c != '"') {
      tokens.emplace_back(RawTokenType::LX_CHARACTER, Str(1, c));
      ++i;
      continue;
    }

    // Otherwise, match the character to known tokens and append them to the
    // token list.
    switch (c) {
      case '#': {
        in_single_line_comment = true;
        ++i;
        continue;
      }
      case '=': {
        tokens.emplace_back(RawTokenType::TK_EQUALS_TO, "=");
        ++i;
        continue;
      }
      case '<': {
        tokens.emplace_back(RawTokenType::TK_LESS_THAN, "<");
        ++i;
        continue;
      }
      case '>': {
        tokens.emplace_back(RawTokenType::TK_GREATER_THAN, ">");
        ++i;
        continue;
      }
      case '+': {
        tokens.emplace_back(RawTokenType::TK_PLUS_SIGN, "+");
        ++i;
        continue;
      }
      case '-': {
        tokens.emplace_back(RawTokenType::TK_HYPHEN, "-");
        ++i;
        continue;
      }
      case '*': {
        tokens.emplace_back(RawTokenType::TK_ASTERISK, "*");
        ++i;
        continue;
      }
      case '/': {
        tokens.emplace_back(RawTokenType::TK_SLASH, "/");
        ++i;
        continue;
      }
      case '%': {
        tokens.emplace_back(RawTokenType::TK_PERCENT_SIGN, "%");
        ++i;
        continue;
      }
      case '(': {
        tokens.emplace_back(RawTokenType::TK_LEFT_PARENTHESIS, "(");
        ++i;
        continue;
      }
      case ')': {
        tokens.emplace_back(RawTokenType::TK_RIGHT_PARENTHESIS, ")");
        ++i;
        continue;
      }
      case '[': {
        tokens.emplace_back(RawTokenType::TK_LEFT_SQUARE_BRACKET, "[");
        ++i;
        continue;
      }
      case ']': {
        tokens.emplace_back(RawTokenType::TK_RIGHT_SQUARE_BRACKET, "]");
        ++i;
        continue;
      }
      case '{': {
        tokens.emplace_back(RawTokenType::TK_LEFT_CURLY_BRACE, "{");
        ++i;
        continue;
      }
      case '}': {
        tokens.emplace_back(RawTokenType::TK_RIGHT_CURLY_BRACE, "}");
        ++i;
        continue;
      }
      case '?': {
        tokens.emplace_back(RawTokenType::TK_QUESTION_MARK, "?");
        ++i;
        continue;
      }
      case ':': {
        tokens.emplace_back(RawTokenType::TK_COLON, ":");
        ++i;
        continue;
      }
      case '&': {
        tokens.emplace_back(RawTokenType::TK_AMPERSAND, "&");
        ++i;
        continue;
      }
      case '|': {
        tokens.emplace_back(RawTokenType::TK_VERTICAL_BAR, "|");
        ++i;
        continue;
      }
      case '^': {
        tokens.emplace_back(RawTokenType::TK_CARET, "^");
        ++i;
        continue;
      }
      case '~': {
        tokens.emplace_back(RawTokenType::TK_TILDE, "~");
        ++i;
        continue;
      }
      case '.': {
        tokens.emplace_back(RawTokenType::TK_PERIOD, ".");
        ++i;
        continue;
      }
      case ',': {
        tokens.emplace_back(RawTokenType::TK_COMMA, ",");
        ++i;
        continue;
      }
      case '@': {
        tokens.emplace_back(RawTokenType::TK_AT_SIGN, "@");
        ++i;
        continue;
      }
      case '_': {
        tokens.emplace_back(RawTokenType::TK_UNDERSCORE, "_");
        ++i;
        continue;
      }
      case '\'': {
        tokens.emplace_back(RawTokenType::TK_APOSTROPHE, "'");
        in_char = not in_char;
        ++i;
        continue;
      }
      case '"': {
        tokens.emplace_back(RawTokenType::TK_QUOTATION_MARK, "\"");
        in_string = not in_string;
        ++i;
        continue;
      }
      case '!': {
        tokens.emplace_back(RawTokenType::TK_EXCLAMATION_MARK, "!");
        ++i;
        continue;
      }
      case ';': {
        tokens.emplace_back(RawTokenType::TK_SEMICOLON, ";");
        ++i;
        continue;
      }
      case ' ': {
        tokens.emplace_back(RawTokenType::TK_SPACE, " ");
        ++i;
        continue;
      }
      case '\n': {
        tokens.emplace_back(RawTokenType::TK_LINE_FEED, "\n");
        in_single_line_comment = false;
        ++i;
        continue;
      }
      case '\r': {
        ++i;
        continue;
      }
      default:
        ;
    }

    // No symbolic tokens match, so try to match a keyword: a whole word (a run of "IsAlNum" characters) spelled as
    // one. Only at a word's start; mid-word nothing can match.
    if (i == 0 or not utils::strings::IsAlNum(_Code[i - 1])) {
      auto end = i;
      while (end < _Code.length() and utils::strings::IsAlNum(_Code[end])) { ++end; }
      const auto word = StrView(_Code).substr(i, end - i);
      const auto kw = genex::find_if(keywords, [word](auto const &k) { return k.first == word; });
      if (kw != keywords.end()) {
        tokens.emplace_back(kw->second, kw->first);
        i = end;
        continue;
      }
    }

    // Try to match individual characters or numbers, otherwise the token is
    // unknown.
    if (('a' <= c and c <= 'z') or ('A' <= c and c <= 'Z')) {
      tokens.emplace_back(RawTokenType::LX_CHARACTER, Str(1, c));
      ++i;
      continue;
    }
    else if ('0' <= c and c <= '9') {
      tokens.emplace_back(RawTokenType::LX_DIGIT, Str(1, c));
      ++i;
      continue;
    }
    else {
      tokens.emplace_back(RawTokenType::SP_UNKNOWN, Str(1, c));
      ++i;
      continue;
    }
  }

  // Add a final EOF token.
  tokens.emplace_back(RawTokenType::SP_EOF, "");
  return tokens;
}

SPP_MOD_END
