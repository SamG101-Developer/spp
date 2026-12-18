module spp.utils.strings;
import genex;

namespace spp::utils::strings {
  /// Decode an escaped character into its legitimate character so that "\n"
  /// actually adds a newline, not a slash and "n".
  static auto DecodeEscapeChar(char c) -> char;

  /// The value of a "\x" escape's two hex digits, or -1 when "at" is not the
  /// position of two hex digits.
  static auto DecodeHexEscape(StrView content, std::size_t at) -> std::int32_t;

  /// Strip the quote (either kind) from each end of a char or string literal
  /// token; empty for a token too short to have both.
  static auto StripLiteralQuotes(StrView token_data) -> StrView;

  /// The length of the UTF-8 scalar a lead byte starts: 1 to 4, and 1 for a
  /// byte that is no lead byte.
  static auto Utf8Length(unsigned char lead) -> std::size_t;

  /// The number of single character edits that turn "s1" into "s2".
  static auto Levenshtein(StrView s1, StrView s2) -> std::size_t;

  /// How alike two strings are, from 0 (nothing shared) to 1 (equal): the
  /// Levenshtein distance against the longer one's length.
  static auto SimilarityRatio(StrView s1, StrView s2) -> double;
}

auto spp::utils::strings::DecodeEscapeChar(const char c) -> char {
  switch (c) {
    case 'n': return '\n';
    case 't': return '\t';
    case 'r': return '\r';
    case '0': return '\0';
    case '\\': return '\\';
    case '\'': return '\'';
    case '"': return '"';
    default: return c;
  }
}

auto spp::utils::strings::DecodeHexEscape(
  const StrView content, const std::size_t at) -> std::int32_t {
  // The numeric value of one hex digit, -1 for a non-digit.
  const auto digit = [](const char c) -> std::int32_t {
    if (c >= '0' and c <= '9') { return c - '0'; }
    if (c >= 'a' and c <= 'f') { return c - 'a' + 10; }
    if (c >= 'A' and c <= 'F') { return c - 'A' + 10; }
    return -1;
  };

  // Both digits must be present ("\x" alone has none) and valid.
  if (at + 1 >= content.size()) { return -1; }
  const auto hi = digit(content[at]);
  const auto lo = digit(content[at + 1]);
  return hi < 0 or lo < 0 ? -1 : hi * 16 + lo;
}

auto spp::utils::strings::StripLiteralQuotes(const StrView token_data) -> StrView {
  return token_data.size() >= 2 ? token_data.substr(1, token_data.size() - 2) : StrView();
}

auto spp::utils::strings::Utf8Length(const unsigned char lead) -> std::size_t {
  return lead < 0x80u ? 1uz
    : (lead >> 5) == 0x6u ? 2uz
    : (lead >> 4) == 0xEu ? 3uz
    : (lead >> 3) == 0x1Eu ? 4uz
    : 1uz;
}

auto spp::utils::strings::ClosestMatch(
  const StrView query, Vec<Str> const &choices) -> Opt<Str> {
  constexpr auto kMinScore = 0.5;
  auto best_score = 0.0;
  auto best_match = Opt<Str>();

  for (auto const &choice : choices) {
    if (choice.starts_with('$')) { continue; }
    const auto score = SimilarityRatio(query, choice);
    if (score >= kMinScore and score > best_score) {
      best_score = score;
      best_match = choice;
    }
  }
  return best_match;
}

auto spp::utils::strings::Levenshtein(
  const StrView s1, const StrView s2) -> std::size_t {
  // Two rows of the edit distance table: the distances from a prefix of "s1"
  // to every prefix of "s2".
  const auto m = s1.length();
  const auto n = s2.length();
  auto prev = Vec<std::size_t>(n + 1);
  auto curr = Vec<std::size_t>(n + 1);
  for (auto j = 0uz; j <= n; ++j) { prev[j] = j; }

  for (auto i = 0uz; i < m; ++i) {
    curr[0] = i + 1;
    for (auto j = 0uz; j < n; ++j) {
      const auto cost = s1[i] == s2[j] ? 0uz : 1uz;
      curr[j + 1] = std::min({curr[j] + 1, prev[j + 1] + 1, prev[j] + cost});
    }
    std::swap(prev, curr);
  }
  return prev[n];
}

auto spp::utils::strings::SimilarityRatio(
  const StrView s1, const StrView s2) -> double {
  const auto max_len = std::max(s1.length(), s2.length());
  if (max_len == 0) { return 1.0; }
  const auto distance = Levenshtein(s1, s2);
  return 1.0 - static_cast<double>(distance) / static_cast<double>(max_len);
}

auto spp::utils::strings::NormaliseIntegerString(
  const StrView digits) -> Str {
  return digits
    | genex::views::filter([](const char c) { return c != '_'; })
    | genex::to<Str>();
}

auto spp::utils::strings::NormaliseFloatString(
  const StrView int_part, const StrView frac_part) -> Str {
  // Each part is a run of decimal digits, as an integer's are.
  return NormaliseIntegerString(int_part) + "." + NormaliseIntegerString(frac_part);
}

auto spp::utils::strings::IsSingleCharLiteral(
  const StrView token_data) -> bool {
  // An escape is a backslash and one character, or "\x" and two hex digits;
  // a UTF-8 scalar is as long as its lead byte says.
  const auto content = StripLiteralQuotes(token_data);
  if (content.empty()) { return false; }
  const auto lead = static_cast<unsigned char>(content[0]);
  const auto expected_len = lead == '\\'
    ? (content.size() >= 2 and content[1] == 'x' ? 4uz : 2uz)
    : Utf8Length(lead);
  return content.size() == expected_len;
}

auto spp::utils::strings::DecodeCharLiteral(
  const StrView token_data) -> std::uint32_t {
  // Defensive guard against an empty literal (eg "''"); a
  // well-formed char always has content.
  const auto content = StripLiteralQuotes(token_data);
  if (content.empty()) { return 0; }

  // Escape sequences, eg "\n" (a backslash followed by a
  // single character), or "\x0b" (two hex digits).
  if (content.size() >= 2 and content[0] == '\\') {
    if (content[1] == 'x') {
      if (const auto hex = DecodeHexEscape(content, 2); hex >= 0) { return static_cast<std::uint32_t>(hex); }
    }
    return static_cast<unsigned char>(DecodeEscapeChar(content[1]));
  }

  // Otherwise decode the single UTF-8 scalar value into its
  // code point: the lead byte's payload bits, then 6 bits from
  // each continuation byte. A lone or cut-short lead is itself.
  const auto lead = static_cast<unsigned char>(content[0]);
  const auto len = Utf8Length(lead);
  if (len == 1 or content.size() < len) { return lead; }
  auto code_point = static_cast<std::uint32_t>(lead & (0x7Fu >> len));
  for (auto i = 1uz; i < len; ++i) {
    code_point = (code_point << 6) | (static_cast<unsigned char>(content[i]) & 0x3Fu);
  }
  return code_point;
}

auto spp::utils::strings::DecodeStringLiteral(
  const StrView token_data) -> Str {
  const auto content = StripLiteralQuotes(token_data);

  // Copy the bytes across, resolving backslash escape
  // sequences; multi-byte UTF-8 bytes pass through.
  auto out = Str();
  out.reserve(content.size());
  for (auto i = 0uz; i < content.size(); ++i) {
    if (content[i] == '\\' and i + 1 < content.size()) {
      if (const auto hex = content[i + 1] == 'x' ? DecodeHexEscape(content, i + 2) : -1; hex >= 0) {
        out += static_cast<char>(hex);
        i += 3;
        continue;
      }
      out += DecodeEscapeChar(content[i + 1]);
      ++i;
    }
    else {
      out += content[i];
    }
  }
  return out;
}

auto spp::utils::strings::Fnv1a64(const StrView text) -> std::uint64_t {
  auto hash = std::uint64_t{0xcbf29ce484222325};
  for (const auto c : text) { hash = (hash ^ static_cast<std::uint8_t>(c)) * 0x100000001b3; }
  return hash;
}

auto spp::utils::strings::Fnv1a32(const StrView text) -> std::uint32_t {
  auto hash = std::uint32_t{0x811c9dc5};
  for (const auto c : text) { hash = (hash ^ static_cast<std::uint8_t>(c)) * 0x01000193u; }
  return hash;
}
