module spp.fuzz.targets;
import spp.asts.module_prototype_ast;
import spp.compiler.prelude;
import spp.lex.lexer;
import spp.parse.parser_spp;
import spp.parse.errors.parser_error;
import spp.utils.error_formatter;
import spp.utils.types;
import std;

namespace spp::fuzz {
  static auto AsCode(Span<const std::uint8_t> input) -> Str;
}

auto spp::fuzz::AsCode(const Span<const std::uint8_t> input) -> Str {
  return {reinterpret_cast<const char *>(input.data()), input.size()};
}

auto spp::fuzz::Lexer(const Span<const std::uint8_t> input) -> void {
  static_cast<void>(lex::Lexer(AsCode(input)).Lex());
}

auto spp::fuzz::Parser(const Span<const std::uint8_t> input) -> void {
  auto lexer = lex::Lexer(AsCode(input), compiler::PreludeFor({"main"}));
  auto tokens = lexer.Lex();
  auto formatter = Shared(utils::errors::ErrorFormatter::ForFile(
    tokens, "fuzz.spp", lexer.PreludeTokenIndex()));
  try {
    static_cast<void>(parse::ParserSpp(std::move(tokens), formatter).Parse());
  }
  catch (parse::errors::SyntacticError const &) {}
}

auto spp::fuzz::Targets() -> Span<const Pair<StrView, Target>> {
  static constexpr auto targets = Arr<Pair<StrView, Target>, 2>{{
    {"lexer", &Lexer},
    {"parser", &Parser},
  }};
  return targets;
}
