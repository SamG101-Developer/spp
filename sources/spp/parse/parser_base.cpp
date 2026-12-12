module;
#include <spp/macros.hpp>

module spp.parse.parser_base;
import spp.lex.tokens;
import spp.parse.errors.parser_error;
import spp.parse.errors.parser_error_builder;
import spp.utils.error_formatter;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::parse::errors, SppSyntaxError);
use_alias(spp::parse::errors, SyntacticErrorBuilder);

SPP_MOD_BEGIN
spp::parse::ParserBase::ParserBase(Vec<lex::RawToken> tokens,
  Shared<utils::errors::ErrorFormatter> const &error_formatter) :
  _Tokens(std::move(tokens)),
  _TokensLen(_Tokens.size()),
  _ErrorBuilder(MakeUnique<errors::SyntacticErrorBuilder<errors::SppSyntaxError>>()),
  _ErrorFormatter(error_formatter ? error_formatter : MakeShared<utils::errors::ErrorFormatter>(_Tokens, "<temp>")) {
  _ErrorBuilder->WithErrorFormatter(_ErrorFormatter.get());

  // Filled from the end, each entry the next one's unless its own token is the kind skipped.
  const auto n = static_cast<std::uint32_t>(_TokensLen);
  _NextNonBlank.resize(n + 1, n);
  _NextNonSpace.resize(n + 1, n);
  _NextNonLineFeed.resize(n + 1, n);
  for (auto i = n; i-- > 0;) {
    const auto type = _Tokens[i].Type;
    const auto is_space = type == lex::RawTokenType::TK_SPACE;
    const auto is_line_feed = type == lex::RawTokenType::TK_LINE_FEED;
    _NextNonBlank[i] = is_space or is_line_feed ? _NextNonBlank[i + 1] : i;
    _NextNonSpace[i] = is_space ? _NextNonSpace[i + 1] : i;
    _NextNonLineFeed[i] = is_line_feed ? _NextNonLineFeed[i + 1] : i;
  }
}

spp::parse::ParserBase::~ParserBase() = default;
SPP_MOD_END
