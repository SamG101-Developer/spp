module;
#include <spp/macros.hpp>

module spp.utils.error_formatter;
import spp.asts.ast;
import spp.utils.strings;
import colex;
import genex;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::asts, Ast);

namespace spp::utils::errors {
  /// The positions below this are no file's. Code the compiler
  /// parses for itself counts its own from 0, so they must not
  /// land in a file.
  static constexpr auto kFirstFilePosition = 1uz << 24;

  /// How many UTF-16 code units a run of UTF-8 encodes to: one for
  /// everything inside the basic multilingual plane, and two for
  /// anything above it, which UTF-16 spells as a surrogate pair.
  /// An editor counts columns in these.
  static auto Utf16Length(const StrView text) -> std::size_t;

  /// The formatters that own positions, in the order they were
  /// made, so by "_Base"; each removes itself when it goes.
  static auto Registered() -> Vec<ErrorFormatter*>&;

  /// The base the next file's formatter is given. Never reused,
  /// so an ast of a freed file is owned by no later one.
  static auto NextBase() -> std::size_t&;
}

auto spp::utils::errors::Utf16Length(const StrView text) -> std::size_t {
  auto units = 0uz;
  for (auto const c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if ((byte & 0xC0u) == 0x80u) { continue; }
    units += byte >= 0xF0u ? 2uz : 1uz;
  }
  return units;
}

auto spp::utils::errors::Registered() -> Vec<ErrorFormatter*>& {
  static auto formatters = Vec<ErrorFormatter*>();
  return formatters;
}

auto spp::utils::errors::NextBase() -> std::size_t& {
  static auto next = kFirstFilePosition;
  return next;
}

SPP_MOD_BEGIN
spp::utils::errors::ErrorFormatter::ErrorFormatter(
  Str source, Str file_path) :
  _Source(std::move(source)),
  _FilePath(std::move(file_path)) {
  _LineStarts.emplace_back(0);
  for (auto i = 0uz; i < _Source.length(); ++i) {
    if (_Source[i] == '\n') { _LineStarts.emplace_back(i + 1); }
  }
}

spp::utils::errors::ErrorFormatter::~ErrorFormatter() {
  if (_Base != 0) { std::erase(Registered(), this); }
}

auto spp::utils::errors::ErrorFormatter::ForFile(
  Str source, Str file_path) -> Unique<ErrorFormatter> {
  // Take the next range, and register the formatter as owning
  // it. This provides unique indexes per formatter.
  auto formatter = MakeUnique<ErrorFormatter>(
    std::move(source), std::move(file_path));

  // Increment the base and assign the formatter into the
  // "registered" list.
  // One more than its length, as the end of a file is a position
  // of it too.
  formatter->_Base = std::exchange(NextBase(), NextBase() + formatter->_Source.length() + 1);
  Registered().emplace_back(formatter.get());
  return formatter;
}

auto spp::utils::errors::ErrorFormatter::ForPrelude(
  Str source, Str file_path) -> Unique<ErrorFormatter> {
  auto formatter = ForFile(std::move(source), std::move(file_path));
  formatter->_IsPrelude = true;
  return formatter;
}

auto spp::utils::errors::ErrorFormatter::Owning(
  const std::size_t position) -> ErrorFormatter* {
  // The last formatter starting at or before the position is the
  // only one that can hold it. It may not: a file between two
  // others can be gone.
  auto const &files = Registered();
  const auto after = std::upper_bound(
    files.begin(), files.end(), position,
    [](const std::size_t at, ErrorFormatter const *file) { return at < file->_Base; });
  if (after == files.begin()) { return nullptr; }
  const auto file = *std::prev(after);
  return file->_OffsetOf(position).has_value() ? file : nullptr;
}

auto spp::utils::errors::ErrorFormatter::Owning(
  Opt<Ast const&> ast) -> ErrorFormatter* {
  // Map into the error formatter "owning" by the ast's
  // start position.
  return ast.has_value() ? Owning(ast->PosStart()) : nullptr;
}

auto spp::utils::errors::ErrorFormatter::WithoutSource(
  Ast const &ast, Str const &tag_message) -> Str {
  using namespace std::string_literals;
  return (colex::fg_bright_white & colex::st_bold) + "In generated code: "s + ast.ToString() + " <- "s + tag_message
    + "\n"s;
}

auto spp::utils::errors::ErrorFormatter::PositionOf(
  const std::size_t offset) const
  -> std::size_t {
  return _Base + offset;
}

auto spp::utils::errors::ErrorFormatter::Source() const -> StrView {
  return _Source;
}

auto spp::utils::errors::ErrorFormatter::_OffsetOf(
  const std::size_t position) const
  -> Opt<std::size_t> {
  if (position < _Base or position - _Base > _Source.length()) { return Nullopt; }
  return position - _Base;
}

auto spp::utils::errors::ErrorFormatter::_UnderlineLength(
  const std::size_t offset, const std::size_t size, const std::size_t line_end) const
  -> std::size_t {
  constexpr auto longest = 1000uz;
  const auto text = StrView(_Source).substr(offset, std::min(size, line_end - std::min(offset, line_end)));
  if (size > longest) {
    auto word = 0uz;
    while (word < text.length() and strings::IsAlNum(text[word])) { ++word; }
    return word;
  }

  // An ast starts outside any quotes, so a "#" outside those that
  // open after it starts a comment.
  auto end = 0uz;
  auto quote = '\0';
  for (; end < text.length() and (quote != '\0' or text[end] != '#'); ++end) {
    if (quote != '\0') { quote = text[end] == quote ? '\0' : quote; }
    else if (text[end] == '"' or text[end] == '\'') { quote = text[end]; }
  }
  while (end > 0 and (text[end - 1] == ' ' or text[end - 1] == '\r')) { --end; }
  return end;
}

auto spp::utils::errors::ErrorFormatter::_LineOf(
  const std::size_t offset) const
  -> std::size_t {
  // How many lines start at or before the byte.
  return static_cast<std::size_t>(genex::upper_bound(_LineStarts, offset) - _LineStarts.begin());
}

auto spp::utils::errors::ErrorFormatter::_LineBounds(
  const std::size_t line) const
  -> Pair<std::size_t, std::size_t> {
  // The next line's start is just past this line's newline.
  const auto first = _LineStarts[line - 1];
  const auto last = line < _LineStarts.size() ? _LineStarts[line] - 1 : _Source.length();
  return {first, last};
}

auto spp::utils::errors::ErrorFormatter::LineColOf(
  const std::size_t position) const
  -> Opt<LineCol> {
  const auto offset = _OffsetOf(position);
  if (_IsPrelude or not offset.has_value()) { return Nullopt; }
  const auto line = _LineOf(*offset);
  return LineCol{.Line = line, .Column = 1 + *offset - _LineBounds(line).first};
}

auto spp::utils::errors::ErrorFormatter::IsPrelude() const -> bool {
  return _IsPrelude;
}

auto spp::utils::errors::ErrorFormatter::IsEndOfFile(
  const std::size_t position) const -> bool {
  return _OffsetOf(position) == _Source.length();
}

auto spp::utils::errors::ErrorFormatter::ErrorRawPos(
  const std::size_t ast_start_pos,
  const std::size_t ast_size,
  Str &&message,
  Str &&tag_message)
  -> Str {
  using namespace std::string_literals;
  return _Render(true, ast_start_pos, ast_size, std::move(tag_message))
    + (colex::reset & colex::fg_bright_red) + message + "\n"s;
}

auto spp::utils::errors::ErrorFormatter::SyntaxErrorRawPos(
  const std::size_t ast_start_pos,
  const std::size_t ast_size,
  Str &&message,
  Str &&tag_message)
  -> Str {
  using namespace std::string_literals;
  if (not IsEndOfFile(ast_start_pos)) {
    return ErrorRawPos(ast_start_pos, ast_size, std::move(message), std::move(tag_message));
  }
  const auto quote = _Quote{
    .Location = "at the end of the file"s,
    .LineNumber = ""s,
    .LineText = "<end of file>"s,
    .LeftPadding = ""s,
    .Carets = " <- "s + (colex::fg_bright_white & colex::st_bold) + tag_message
  };
  return _RenderQuote(true, quote) + (colex::reset & colex::fg_bright_red) + message + "\n"s;
}

auto spp::utils::errors::ErrorFormatter::ErrorRawPosMinimal(
  const std::size_t ast_start_pos,
  const std::size_t ast_size,
  Str &&tag_message)
  -> Str {
  return _Render(false, ast_start_pos, ast_size, std::move(tag_message));
}

auto spp::utils::errors::ErrorFormatter::_Render(
  const bool is_error,
  const std::size_t ast_start_pos,
  const std::size_t ast_size,
  Str &&tag_message) const
  -> Str {
  //
  return _RenderQuote(is_error, _QuoteRawPos(ast_start_pos, ast_size, std::move(tag_message)));
}

auto spp::utils::errors::ErrorFormatter::_RenderQuote(
  const bool is_error, _Quote const &quote) const
  -> Str {
  using namespace std::string_literals;
  const auto heading = is_error ? "Error in file '"s : "Context from file '"s;
  const auto quoted = is_error ? (colex::fg_bright_red & colex::st_bold) : (colex::fg_bright_green & colex::st_bold);
  const auto carets = is_error ? (colex::reset & colex::fg_bright_red) : (colex::reset & colex::fg_bright_green);

  // "path:line:col" is what an IDE's console links to that place.
  const auto line1 = (colex::fg_bright_white & colex::st_bold) + heading + _FilePath + quote.PathSuffix + "', "s +
    quote.Location + ":\n";
  const auto line2 = (colex::fg_bright_white & colex::st_bold) + quote.LeftPadding + " |\n"s;
  const auto line3 = quoted + quote.LineNumber + " | "s + quote.LineText + "\n"s;
  const auto line4 = (colex::fg_bright_white & colex::st_bold) + quote.LeftPadding + " |"s;
  const auto line5 = carets + quote.Carets + "\n"s;
  return line1 + line2 + line3 + line4 + line5;
}

auto spp::utils::errors::ErrorFormatter::ErrorAst(
  Ast const &ast, Str &&message, Str &&tag_message) -> Str {
  return ErrorRawPos(
    ast.PosStart(), ast.PosEnd() - ast.PosStart(),
    std::move(message), std::move(tag_message));
}

auto spp::utils::errors::ErrorFormatter::FilePath() const
  -> Str const& {
  // Getter for the filepath.
  return _FilePath;
}

auto spp::utils::errors::ErrorFormatter::SpanOfRawPos(
  const std::size_t ast_start_pos,
  const std::size_t ast_size) const
  -> SourceSpan {
  // A position with no place in the author's source has no line
  // or column to report, only the file it was reached from.
  const auto loc = _LocateRawPos(ast_start_pos, ast_size);
  if (loc.Generated or _IsPrelude) { return SourceSpan{.File = _FilePath}; }

  // An editor's lines are zero-based.
  const auto line = loc.Line - 1;
  return SourceSpan{
    .File = _FilePath,
    .StartLine = line,
    .StartCol = loc.StartCol,
    .EndLine = line,
    .EndCol = loc.StartCol + loc.Cols,
    .Generated = false
  };
}

auto spp::utils::errors::ErrorFormatter::SpanOfAst(
  Opt<asts::Ast const&> ast) const
  -> SourceSpan {
  if (not ast.has_value()) { return SourceSpan{.File = _FilePath}; }
  // Forwards into the raw pos overload using the start and ast
  // size.
  return SpanOfRawPos(ast->PosStart(), ast->Size());
}

auto spp::utils::errors::ErrorFormatter::SpanAcross(
  const std::size_t start_pos,
  const std::size_t end_pos) const
  -> SourceSpan {
  // Span from the start position 1 byte forward. If this is
  // compiler generated code (pos 0 effectively), then return
  // an empty span.
  const auto start = SpanOfRawPos(start_pos, 1);
  if (start.Generated) { return SourceSpan{.File = _FilePath}; }

  // Otherwise, do the same for the end of the ast. This is
  // because it might be on a separate line to the start of
  // the span request.
  const auto end = SpanOfRawPos(end_pos, 1);
  if (end.Generated) { return start; }

  // Otherwise, span between the two positions queried from
  // the span calls.
  return SourceSpan{
    .File = _FilePath,
    .StartLine = start.StartLine,
    .StartCol = start.StartCol,
    .EndLine = end.StartLine,
    .EndCol = end.StartCol,
    .Generated = false
  };
}

auto spp::utils::errors::ErrorFormatter::SpanOfWholeFile() const
  -> SourceSpan {
  // Every line, to the one after the last newline. Lines are
  // zero-based here.
  return SourceSpan{.File = _FilePath, .EndLine = _LineStarts.size() - 1, .Generated = false};
}

auto spp::utils::errors::ErrorFormatter::_LocateRawPos(
  const std::size_t ast_start_pos,
  const std::size_t ast_size) const
  -> _RawLocation {
  // Synthetic/generated ASTs have no real source position, and a
  // position that is not this file's (another file's ast, or code
  // the compiler parsed for itself) has none here either. A
  // prelude position still has its line quoted (the prelude's own
  // "use"), with no line number.
  const auto offset = _OffsetOf(ast_start_pos);
  if (not offset.has_value()) {
    auto nowhere = _RawLocation();
    nowhere.Generated = true;
    return nowhere;
  }

  // The line it is on, as it is in the file, with the whitespace
  // ending it dropped (a "\r" among it).
  const auto source = StrView(_Source);
  const auto line = _LineOf(*offset);
  const auto [first, last] = _LineBounds(line);
  auto text = source.substr(first, last - first);
  while (text.ends_with(' ') or text.ends_with('\r')) { text.remove_suffix(1); }

  // Something is always underlined, whatever the ast's length.
  const auto underlined = source.substr(*offset, _UnderlineLength(*offset, ast_size, last));
  return {
    .Line = line,
    .LineText = Str(text),
    .StartCol = Utf16Length(source.substr(first, *offset - first)),
    .Cols = std::max(1uz, Utf16Length(underlined))
  };
}

auto spp::utils::errors::ErrorFormatter::_QuoteRawPos(
  const std::size_t ast_start_pos,
  const std::size_t ast_size,
  Str &&tag_message) const
  -> _Quote {
  using namespace std::literals;

  const auto loc = _LocateRawPos(ast_start_pos, ast_size);
  if (loc.Generated) {
    return {
      .Location = "in generated code"_str,
      .LineNumber = ""_str,
      .LineText = "<generated code>"_str,
      .LeftPadding = ""_str,
      .Carets = " <- "s + (colex::fg_bright_white & colex::st_bold) + tag_message
    };
  }

  // The caret row is drawn under the quoted text, one column in
  // from the gutter ("N | source" against "  |carets").
  auto carets = Str(loc.StartCol + 1, ' ') + Str(loc.Cols, '^');
  carets += (colex::fg_bright_white & colex::st_bold) + " <- "s + tag_message;

  // A line of the prelude ("kPrelude", copied into every module)
  // has no number, as no user wrote it: something in it std does
  // not have means this compiler and its std do not match.
  // The suffix's column is one-based.
  const auto line_number = _IsPrelude ? Str() : std::to_string(loc.Line);
  return {
    .Location = _IsPrelude
      ? "in the prelude every file imports (this compiler and its std do not match)"_str
      : "on line "s + line_number,
    .PathSuffix = _IsPrelude ? Str() : ":"s + line_number + ":"s + std::to_string(loc.StartCol + 1),
    .LineNumber = line_number,
    .LineText = loc.LineText,
    .LeftPadding = Str(line_number.length(), ' '),
    .Carets = std::move(carets)
  };
}

SPP_MOD_END
