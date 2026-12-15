module;
#include <spp/macros.hpp>

export module spp.fuzz.targets;
import spp.utils.types;
import std;

namespace spp::fuzz {
  /// A fuzz target: one compiler stage run over an input, as libFuzzer ("spp_fuzz_<name>") and the regression replay
  /// in "spp_tests" ("SppFuzzRegressions") both drive it. The right answer to bad input (a syntax error) is caught
  /// inside; anything else escaping, a crash or a sanitizer report is a finding.
  SPP_EXP_FUN using Target = auto (*)(Span<const std::uint8_t> input) -> void;

  /// Lex the input with no prelude. The lexer has no error path (an unknown character becomes an "SP_UNKNOWN" token
  /// for the parser to reject), so nothing is caught.
  SPP_EXP_FUN auto Lexer(Span<const std::uint8_t> input) -> void;

  /// Lex and parse the input as "compiler_boot" does a module: the prelude behind it, an error formatter that hides
  /// it, and a syntax error rendered as it is raised. Catches "SyntacticError".
  SPP_EXP_FUN auto Parser(Span<const std::uint8_t> input) -> void;

  /// Every target by name: its folder under "tests/fuzz/regressions" and its libFuzzer binary "spp_fuzz_<name>".
  SPP_EXP_FUN auto Targets() -> Span<const Pair<StrView, Target>>;
}
