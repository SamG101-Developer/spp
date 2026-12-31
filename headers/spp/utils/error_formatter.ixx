module;
#include <spp/macros.hpp>

export module spp.utils.error_formatter;
import spp.utils.types;
import std;

use(spp::asts, struct Ast);
use(spp::utils::errors, class ErrorFormatter);
use(spp::utils::errors, struct SourceSpan);
use(spp::utils::errors, struct LineCol);

/// Where a piece of source sits, as an editor counts it: a
/// zero-based line, and zero-based columns measured in UTF-16
/// code units, which is what the language server protocol
/// measures a position in.
SPP_EXP_CLS struct spp::utils::errors::SourceSpan {
  Str File;
  std::size_t StartLine = 0;
  std::size_t StartCol = 0;
  std::size_t EndLine = 0;
  std::size_t EndCol = 0;
  bool Generated = true; /// Compiler generated (not in source).
};

/// Where a position sits in its file, as debug info and a
/// compiler's own messages count it: a one-based line, and a
/// one-based column in bytes.
SPP_EXP_CLS struct spp::utils::errors::LineCol {
  std::size_t Line = 0;
  std::size_t Column = 0;
};

/// The error formatter is the single place where all errors
/// are processed and displayed. They apply the colours, any
/// formatting, "^^^" strings, etc.
SPP_EXP_CLS class spp::utils::errors::ErrorFormatter {
public:
  /// A formatter that owns no positions: for code the compiler
  /// parses for itself, whose asts no file holds, and so read as
  /// generated.
  ErrorFormatter(
    Str source, Str file_path);

  ~ErrorFormatter();
  ErrorFormatter(ErrorFormatter const &) = delete;
  ErrorFormatter(ErrorFormatter &&) = delete;
  auto operator=(ErrorFormatter const &) -> ErrorFormatter& = delete;
  auto operator=(ErrorFormatter &&) -> ErrorFormatter& = delete;

  /// The formatter of a source file. A file's positions are its
  /// own ("PositionOf"): each file is given a range no other file
  /// has, so any position names the file it came from ("Owning").
  SPP_ATTR_NODISCARD static auto ForFile(
    Str source, Str file_path) -> Unique<ErrorFormatter>;

  /// "ForFile" of the prelude, whose lines are quoted as its own
  /// and have no place in the author's source.
  SPP_ATTR_NODISCARD static auto ForPrelude(
    Str source, Str file_path) -> Unique<ErrorFormatter>;

  /// The formatter of the file "position" lies in, or none for a
  /// position no file holds (generated code, code the compiler
  /// parsed for itself).
  SPP_ATTR_NODISCARD static auto Owning(
    std::size_t position) -> ErrorFormatter*;

  /// "Owning" the ast's start position.
  SPP_ATTR_NODISCARD static auto Owning(
    Opt<Ast const&> ast) -> ErrorFormatter*;

  /// An ast no file holds, quoted with no formatter: what it says,
  /// written out, as there is no line to show.
  SPP_ATTR_NODISCARD static auto WithoutSource(
    Ast const &ast, Str const &tag_message) -> Str;

  /// The position an ast at byte "offset" of this file has: what
  /// the parser stamps.
  SPP_ATTR_NODISCARD auto PositionOf(
    std::size_t offset) const -> std::size_t;

  /// The file's text, which the lexer and parser read tokens' text
  /// from: it lives as long as the formatter.
  SPP_ATTR_NODISCARD auto Source() const -> StrView;

  /// Whether this is the prelude's formatter: no line of its file
  /// is one the author wrote.
  SPP_ATTR_NODISCARD auto IsPrelude() const -> bool;

  /// Whether a position of this file is the end of it, past all
  /// that is written there.
  SPP_ATTR_NODISCARD auto IsEndOfFile(
    std::size_t position) const -> bool;

  /// Given an ast position and size, throw the error with
  /// the string built from the error builder.
  SPP_ATTR_COLD auto ErrorRawPos(
    std::size_t ast_start_pos, std::size_t ast_size,
    Str &&message, Str &&tag_message) -> Str;

  /// A syntax error, as "ErrorRawPos", except that the end of the
  /// file (where an unclosed "{" is found) is said to be that, as
  /// it has no line to quote.
  SPP_ATTR_COLD auto SyntaxErrorRawPos(
    std::size_t ast_start_pos, std::size_t ast_size,
    Str &&message, Str &&tag_message) -> Str;

  /// Given an ast position and size, throw the error with
  /// the minimally formatted version of the error builder
  /// output.
  SPP_ATTR_COLD auto ErrorRawPosMinimal(
    std::size_t ast_start_pos, std::size_t ast_size,
    Str &&tag_message) -> Str;

  /// Given an entire ast, use the ast properties to
  /// determine what to highlight, and throw the error.
  SPP_ATTR_COLD auto ErrorAst(
    Ast const &ast, Str &&message, Str &&tag_message) -> Str;

  /// The span an ast covers, for a consumer that wants the
  /// position itself rather than a quote of the line: the json
  /// diagnostics, and the language server behind them. Same
  /// numbers the carets are drawn from, in the units an editor
  /// counts in.
  SPP_ATTR_NODISCARD auto SpanOfRawPos(
    std::size_t ast_start_pos, std::size_t ast_size) const -> SourceSpan;

  /// The file this formatter reports positions in. Answers whether a position is worth locating at all, without
  /// locating it.
  SPP_ATTR_NODISCARD auto FilePath() const -> Str const&;

  /// "SpanOfRawPos" over an ast's own start and end.
  SPP_ATTR_NODISCARD auto SpanOfAst(
    Opt<Ast const&> ast) const -> SourceSpan;

  /// The whole of what lies between two positions, across as many lines as it takes. The spans above stop at the end
  /// of the line they start on, because a quoted error shows one line; a region an editor asks "is the caret in this"
  /// of cannot.
  SPP_ATTR_NODISCARD auto SpanAcross(
    std::size_t start_pos, std::size_t end_pos) const -> SourceSpan;

  /// The whole file, for a scope that covers it rather than sitting at a position in it.
  SPP_ATTR_NODISCARD auto SpanOfWholeFile() const -> SourceSpan;

  /// The line and column a position of this file is at, or none
  /// for one with no place in the author's source (generated
  /// code, the prelude, another file's position). For
  /// every instruction's debug location, so a lookup in the line
  /// table, not a scan.
  SPP_ATTR_NODISCARD auto LineColOf(
    std::size_t position) const -> Opt<LineCol>;

private:
  /// Everything both the quoted line and the span are built
  /// from: which line the position falls on, that line's text,
  /// and the zero-based column the underlined part starts at and
  /// how many it covers, as an editor counts them ("SourceSpan").
  struct _RawLocation {
    bool Generated = false;
    std::size_t Line = 0;
    Str LineText;
    std::size_t StartCol = 0;
    std::size_t Cols = 0;
  };

  /// A position quoted for an error: where it is ("on line 3"),
  /// the same as a suffix to the file path (":3:5", which an
  /// IDE's console turns into a link to that line and column),
  /// the line's number and text, the gutter's padding, and the
  /// caret row under the quoted text.
  struct _Quote {
    Str Location;
    Str PathSuffix;
    Str LineNumber;
    Str LineText;
    Str LeftPadding;
    Str Carets;
  };

  /// Locate a raw position: the shared half of the quote and
  /// the span, with no formatting of any kind.
  SPP_ATTR_NODISCARD auto _LocateRawPos(
    std::size_t ast_start_pos, std::size_t ast_size) const -> _RawLocation;

  /// The byte offset into this file a position is, if it is one
  /// of this file's. The end of the file is one.
  SPP_ATTR_NODISCARD auto _OffsetOf(
    std::size_t position) const -> Opt<std::size_t>;

  /// The one-based line the byte at "offset" is on.
  SPP_ATTR_NODISCARD auto _LineOf(
    std::size_t offset) const -> std::size_t;

  /// The bytes of one-based "line", as [first, last), without the
  /// newline that ends it.
  SPP_ATTR_NODISCARD auto _LineBounds(
    std::size_t line) const -> Pair<std::size_t, std::size_t>;

  /// How many bytes to underline of an ast "size" bytes long at
  /// "offset", on a line ending at "line_end": as much of it as
  /// is on the line, without a comment behind it. One too long to
  /// underline (a whole function) has its first word underlined.
  SPP_ATTR_NODISCARD auto _UnderlineLength(
    std::size_t offset, std::size_t size, std::size_t line_end) const -> std::size_t;

  /// The file's text, as it was read.
  Str _Source;

  /// This file's first position (0 for a formatter owning none):
  /// byte "i" is at position "_Base + i".
  std::size_t _Base = 0;

  /// The file path of the source file being parsed.
  Str _FilePath;

  /// Whether the file is the prelude ("IsPrelude").
  bool _IsPrelude = false;

  /// Where each line starts in "_Source", the first line first.
  /// Every newline ends one, those inside a string literal too, so
  /// a line counts as the author's editor counts it.
  Vec<std::size_t> _LineStarts;

  /// The core error formatter. Handles almost all formatting
  /// between the different entry api functions.
  auto _QuoteRawPos(
    std::size_t ast_start_pos, std::size_t ast_size,
    Str &&tag_message) const -> _Quote;

  /// An error ("is_error", red, headed "Error") or its context
  /// (green, headed "Context") quoted at a position.
  SPP_ATTR_NODISCARD auto _Render(
    bool is_error, std::size_t ast_start_pos, std::size_t ast_size,
    Str &&tag_message) const -> Str;

  /// "_Render" of a quote already made.
  SPP_ATTR_NODISCARD auto _RenderQuote(
    bool is_error, _Quote const &quote) const -> Str;
};
