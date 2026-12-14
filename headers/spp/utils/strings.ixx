module;
#include <spp/macros.hpp>

export module spp.utils.strings;
import spp.utils.types;
import std;

namespace spp::utils::strings {
  /// Check if a character is alphanumeric (a-z, A-Z, 0-9) or an underscore.
  /// Inline, because the lexer asks it of every character.
  SPP_EXP_FUN SPP_ATTR_HOT inline auto IsAlNum(const char c) -> bool {
    return (c >= 'a' and c <= 'z')
      or (c >= 'A' and c <= 'Z')
      or (c >= '0' and c <= '9')
      or c == '_';
  }

  /// Find the closest match to "query" among "choices", or
  /// "Nullopt" if none is at least half alike ("SimilarityRatio"
  /// 0.5): a suggestion that shares less is no help. A choice the
  /// compiler generated ("$...") is never suggested.
  SPP_EXP_FUN SPP_ATTR_COLD auto ClosestMatch(
    StrView query, Vec<Str> const &choices) -> Opt<Str>;

  /// Strip every underscore from the digits of an integer
  /// literal, so it can be read as a number ("StrToApInt").
  /// A base prefix ("0x", "0o", "0b") is kept. Takes the raw
  /// token text without the sign or type suffix.
  SPP_EXP_FUN auto NormaliseIntegerString(StrView digits) -> Str;

  /// Join the parts of a float literal into one decimal string,
  /// "integer_part.fractional_part", with every underscore
  /// stripped, so it can be read as a number ("StrToApFloat").
  /// Takes the parts without the sign, dot or type suffix.
  SPP_EXP_FUN auto NormaliseFloatString(
    StrView int_part, StrView frac_part) -> Str;

  /// Whether a single-quoted char literal token (quotes included) holds
  /// exactly one character: an escape ("\n", or "\x0b"), or one UTF-8
  /// scalar, whose length its lead byte gives. The same rules
  /// "DecodeCharLiteral" reads it by.
  SPP_EXP_FUN auto IsSingleCharLiteral(StrView token_data) -> bool;

  /// Decode a single-quoted char literal token (quotes
  /// included, e.g. "'a'") into its Unicode code point.
  /// Handles escape sequences (e.g. "\n") and multi-byte UTF-8
  /// scalar values.
  SPP_EXP_FUN auto DecodeCharLiteral(StrView token_data) -> std::uint32_t;

  /// Decode a double-quoted string literal token (quotes
  /// included, e.g. "\"ab\"") into its raw bytes, resolving
  /// escape sequences (e.g. "\n"). Multi-byte UTF-8 bytes pass
  /// through unchanged.
  SPP_EXP_FUN auto DecodeStringLiteral(StrView token_data) -> Str;

  /// The FNV-1a hash of "text"'s bytes, 64- and 32-bit. Stable across builds and hosts: symbol name hashes
  /// ("$h..."), the line table's function hashes (sppc computes the same, backtrace/common.h) and CFI type ids.
  SPP_EXP_FUN auto Fnv1a64(StrView text) -> std::uint64_t;
  SPP_EXP_FUN auto Fnv1a32(StrView text) -> std::uint32_t;
}
