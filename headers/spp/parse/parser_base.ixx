module;
#include <spp/macros.hpp>

export module spp.parse.parser_base;
import spp.lex.tokens;
import spp.utils.error_formatter;
import spp.utils.types;
import std;

use(spp::parse::errors, struct SppSyntaxError);
use(spp::parse::errors, (typename T) struct SyntacticErrorBuilder);
use(spp::parse, class ParserBase);

/// The base class for all parsers. This is so that we can have a consistent set
/// of tools for parsing, and currently there is only the standard s++ parser,
/// but will expand to possibly have a restricted "stub" parser for ffi stub
/// files.
SPP_EXP_CLS class spp::parse::ParserBase {
public:
  /// Parse a file's tokens, whose text the file's formatter holds and quotes
  /// errors from.
  ParserBase(
    Vec<lex::RawToken> tokens,
    Shared<utils::errors::ErrorFormatter> const &error_formatter);

  /// Parse code that is not a file's: what the compiler writes for itself. A
  /// syntax error quotes it from "<temp>".
  explicit ParserBase(Str const &code);

  virtual ~ParserBase();

protected:
  /// The position of the token at "index", to stamp an ast with.
  SPP_ATTR_NODISCARD auto _PositionOf(std::size_t index) const -> std::size_t;

  /// The text of the token at "index", as written.
  SPP_ATTR_NODISCARD auto _TextOf(std::size_t index) const -> StrView;

  /// The current position through the token set.
  std::size_t _Pos = 0uz;

  /// The token set being parsed.
  Vec<lex::RawToken> _Tokens = {};

  /// The local error builder.
  Unique<SyntacticErrorBuilder<SppSyntaxError>> _ErrorBuilder;

  /// The error formatter to use, bound to the token set.
  Shared<utils::errors::ErrorFormatter> _ErrorFormatter;
};
