module;
#include <spp/macros.hpp>

module spp.lex.lexer;
import spp.utils.strings;
import spp.utils.types;
import genex;
import magic_enum;

namespace spp::lex {
  /// Every kind whose name starts with "prefix", with its spelling, the longest
  /// spelling first and otherwise in the enum's order.
  static auto SpellingsOf(StrView prefix) -> Vec<Pair<Str, SppTokenType>>;

  /// The kind of a word (a run of letters, digits and underscores).
  static auto KindOfWord(StrView word) -> SppTokenType;

  /// The symbol "text" starts with, as its kind and length: the longest one, so
  /// "<<=" is not "<<" then "=".
  static auto SymbolAt(StrView text) -> Opt<Pair<SppTokenType, std::size_t>>;
}

auto spp::lex::SpellingsOf(const StrView prefix) -> Vec<Pair<Str, SppTokenType>> {
  auto out = Vec<Pair<Str, SppTokenType>>();
  for (auto const &[kind, name] : magic_enum::enum_entries<SppTokenType>()) {
    if (name.starts_with(prefix)) { out.emplace_back(TokToString(kind), kind); }
  }
  std::stable_sort(out.begin(), out.end(), [](auto const &a, auto const &b) {
    return a.first.length() > b.first.length();
  });
  return out;
}

auto spp::lex::KindOfWord(const StrView word) -> SppTokenType {
  static const auto keywords = SpellingsOf("KW_");
  const auto first = word.front();
  if (first >= '0' and first <= '9') { return SppTokenType::LX_NUMBER; }

  // A name cannot start with an underscore, so "_x" is nothing.
  if (first == '_') { return word.length() == 1 ? SppTokenType::TK_UNDERSCORE : SppTokenType::SP_UNKNOWN; }
  if (first >= 'A' and first <= 'Z') { return SppTokenType::LX_TYPE_IDENTIFIER; }
  const auto kw = genex::find_if(keywords, [word](auto const &k) { return k.first == word; });
  return kw != keywords.end() ? kw->second : SppTokenType::LX_IDENTIFIER;
}

auto spp::lex::SymbolAt(const StrView text) -> Opt<Pair<SppTokenType, std::size_t>> {
  static const auto symbols = SpellingsOf("TK_");
  const auto symbol = genex::find_if(symbols, [text](auto const &s) { return text.starts_with(s.first); });
  if (symbol == symbols.end()) { return Nullopt; }
  return Pair(symbol->second, symbol->first.length());
}

SPP_MOD_BEGIN
spp::lex::Lexer::Lexer(const StrView code)
  : _Code(code) {
}

auto spp::lex::Lexer::Lex() -> Vec<RawToken> {
  auto tokens = Vec<RawToken>();
  auto at = 0uz;
  auto after_blank = false;
  auto after_newline = false;

  // Add the token of "length" bytes starting at "at", and move past it.
  const auto add = [&](const SppTokenType type, const std::size_t length) {
    tokens.emplace_back(
      type, after_blank, after_newline, static_cast<std::uint32_t>(at), static_cast<std::uint32_t>(length));
    at += length;
    after_blank = after_newline = false;
  };

  while (at < _Code.length()) {
    const auto c = _Code[at];

    if (c == ' ' or c == '\r' or c == '\n') {
      after_blank = true;
      after_newline = after_newline or c == '\n';
      ++at;
    }

    // A comment, up to the line break ending it.
    else if (c == '#') {
      after_blank = true;
      at = std::min(_Code.find('\n', at), _Code.length());
    }

    // A string or character, which has no escape for its own quote. One that is
    // never closed takes the rest of the file, but only its quote is the token.
    else if (c == '"' or c == '\'') {
      if (const auto close = _Code.find(c, at + 1); close != StrView::npos) {
        add(c == '"' ? SppTokenType::LX_STRING : SppTokenType::LX_CHAR, close + 1 - at);
      }
      else {
        add(SppTokenType::SP_UNCLOSED, 1);
        at = _Code.length();
      }
    }

    else if (utils::strings::IsAlNum(c)) {
      auto end = at;
      while (end < _Code.length() and utils::strings::IsAlNum(_Code[end])) { ++end; }
      add(KindOfWord(_Code.substr(at, end - at)), end - at);
    }

    else if (const auto symbol = SymbolAt(_Code.substr(at)); symbol.has_value()) {
      add(symbol->first, symbol->second);
    }

    // Text that is not ASCII is kept together, so no character is cut in half.
    else {
      const auto is_ascii = [this](const std::size_t i) { return static_cast<unsigned char>(_Code[i]) < 0x80u; };
      auto end = at + 1;
      while (not is_ascii(at) and end < _Code.length() and not is_ascii(end)) { ++end; }
      add(SppTokenType::SP_UNKNOWN, end - at);
    }
  }

  add(SppTokenType::SP_EOF, 0);
  return tokens;
}

SPP_MOD_END
