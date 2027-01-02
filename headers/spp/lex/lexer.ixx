module;
#include <spp/macros.hpp>

export module spp.lex.lexer;
import spp.lex.tokens;
import spp.utils.types;
import std;

use(spp::lex, class Lexer);

/// The lexer is responsible for converting source code into a list of tokens.
SPP_EXP_CLS class spp::lex::Lexer {
public:
  /// Build the lexer over the code, which has to outlive it.
  explicit Lexer(StrView code);

  /// Call the lex method on the built lexer. This detaches the construction of
  /// the lexer from the actual scan and token production.
  SPP_ATTR_NODISCARD auto Lex() -> Vec<RawToken>;

private:
  /// The source code (one module at a time).
  StrView _Code;
};
