module;
#include <spp/macros.hpp>

export module spp.parse.errors.parser_error_builder;
import spp.lex.tokens;
import spp.utils.error_formatter;
import spp.utils.errors;
import spp.utils.types;
import genex;
import magic_enum;
import std;

namespace spp::parse::errors {
  SPP_EXP_CLS
  template <typename T>
  struct SyntacticErrorBuilder;
}

namespace spp::parse {
  SPP_EXP_CLS class ParserSpp;
}

namespace spp::parse::errors {
  /// Convert a token into a descriptor based on the type of
  /// token. Used in error messages about parsing. Must be TU
  /// local (not hidden) for below usage - might be GCC bug.
  SPP_ATTR_COLD inline auto TokenTypeForMessage(
    const lex::SppTokenType token) -> Str {
    switch (token) {
      case lex::SppTokenType::LX_IDENTIFIER: return "an identifier";
      case lex::SppTokenType::LX_NUMBER: return "a number";
      case lex::SppTokenType::LX_STRING: return "a string";
      case lex::SppTokenType::LX_CHAR: return "a character literal";
      case lex::SppTokenType::LX_TYPE_IDENTIFIER: return "a type name";
      case lex::SppTokenType::TK_NEWLINE: return "a new line";
      default: {
        const auto spelling = Str(lex::TokToString(token));
        return spelling.empty() ? Str() : "'" + spelling + "'";
      }
    }
  }
}

/// The synactic error builder receives the error string from
/// the parser, and injects the expected token set into the
/// error message.
SPP_EXP_CLS template <typename T>
struct spp::parse::errors::SyntacticErrorBuilder final : utils::errors::AbstractErrorBuilder<T> {
  /// The index of the token the parser got furthest to (none before it fails
  /// at one), and before "Raise", where that token is in the source.
  Opt<std::size_t> Pos;
  std::size_t Offset = 0;
  std::size_t Length = 0;

  /// The token kinds expected at "Pos", by value: set on every failed token, read once if the parse fails.
  std::bitset<magic_enum::enum_count<lex::SppTokenType>()> Tokens;

  SPP_ATTR_COLD SyntacticErrorBuilder() = default;
  ~SyntacticErrorBuilder() override = default;

  /// Raise the syntactic-level error, doing some stringification
  /// based on tokens and their "categories", and injecting
  /// the tokens into the message.
  SPP_ATTR_COLD SPP_ATTR_NORETURN auto Raise() -> void override {
    using namespace std::string_literals;

    // Everything the parser could have accepted here, which it
    // collected as it failed each alternative in turn. Sorted by
    // name, since several kinds share one.
    auto token_names = Vec<Str>();
    for (auto i = 0uz; i < Tokens.size(); ++i) {
      if (not Tokens.test(i)) { continue; }
      auto name = TokenTypeForMessage(static_cast<lex::SppTokenType>(i));
      if (name.empty()) { continue; }
      if (genex::contains(token_names, name)) { continue; }
      token_names.emplace_back(std::move(name));
    }
    token_names |= genex::actions::sort;

    // Build the token set string by appending the token
    // (stringified) into a running string, with a ", "
    // separator (except for the end).
    auto token_set_str = Str();
    for (auto const &name : token_names) { token_set_str += (token_set_str.empty() ? "" : ", ") + name; }
    if (token_set_str.empty()) { token_set_str = "something else"; }

    // Replace the "£" with the string tokens, completing
    // the error message. A message with no "£" says what is
    // wrong without them, and is complete as it is.
    constexpr auto placeholder = StrView("£");
    auto err_msg = this->_ErrObj->Header;
    if (const auto at = err_msg.find(placeholder); at != Str::npos) {
      err_msg.replace(at, placeholder.size(), std::move(token_set_str));
    }

    // Inject the error message into the error object for
    // this builder, and call the internal raise steps for
    // the abstract builder.
    this->_ErrObj->Message = err_msg;

    const auto position = this->_ErrFormatters[0]->PositionOf(Offset);
    this->_ErrObj->Span = this->_ErrFormatters[0]->SpanOfRawPos(position, Length);
    this->_ErrObj->Messages = {
      this->_ErrFormatters[0]->SyntaxErrorRawPos(
        position, Length, std::move(err_msg), "Syntax error")
    };
    utils::errors::AbstractErrorBuilder<T>::Raise();
  }
};
