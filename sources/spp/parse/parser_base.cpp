module;
#include <spp/macros.hpp>

module spp.parse.parser_base;
import spp.lex.lexer;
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
  _ErrorBuilder(MakeUnique<errors::SyntacticErrorBuilder<errors::SppSyntaxError>>()),
  _ErrorFormatter(error_formatter) {
  _ErrorBuilder->WithErrorFormatter(*_ErrorFormatter);
}

spp::parse::ParserBase::ParserBase(Str const &code) :
  ParserBase(lex::Lexer(code).Lex(), MakeShared<utils::errors::ErrorFormatter>(code, "<temp>")) {
}

spp::parse::ParserBase::~ParserBase() = default;

auto spp::parse::ParserBase::_PositionOf(const std::size_t index) const -> std::size_t {
  return _ErrorFormatter->PositionOf(_Tokens[index].Offset);
}

auto spp::parse::ParserBase::_TextOf(const std::size_t index) const -> StrView {
  return _ErrorFormatter->Source().substr(_Tokens[index].Offset, _Tokens[index].Length);
}
SPP_MOD_END
