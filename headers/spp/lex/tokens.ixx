module;
#include <spp/macros.hpp>

export module spp.lex.tokens;
import spp.utils.types;
import std;

use(spp::lex, enum class SppTokenType);
use(spp::lex, struct RawToken);
use(spp::lex, class Token);
use(spp::lex, struct Lexeme);

namespace spp::lex {
  /// How a kind is spelled in source; empty for one with no spelling of its own (a name, a literal).
  SPP_EXP_FUN constexpr auto TokToString(SppTokenType token) noexcept -> StrView;

  /// The binary operator a spelling is ("+", "<=", "and"), among those a compile-time expression can be: arithmetic,
  /// bitwise, comparisons, "and"/"or". Spelled as "TokToString" spells them.
  SPP_EXP_FUN auto BinaryOperatorOf(StrView spelling) -> Opt<SppTokenType>;

  /// Whether a binary operator yields "Bool": the comparisons and "and"/"or".
  SPP_EXP_FUN auto IsBoolYieldingOperator(SppTokenType token) noexcept -> bool;
}

// TODO: Rename all constants to kConstant format.

/// The kinds of token: what the lexer makes of the source, and what a "Token"
/// is. Two spellings have a second kind that only the parser gives, by where it
/// finds them: TK_BORROW ("&") and TK_VERTICAL_BAR ("|"). The lexer takes the
/// first kind of a spelling here.
SPP_EXP_CLS enum class spp::lex::SppTokenType {
  SP_NO_TOK, ///< No token: what an absent "Token" is.

  LX_CHAR,
  LX_STRING,
  LX_NUMBER,
  LX_IDENTIFIER, ///< A name starting with a lower-case letter.
  LX_TYPE_IDENTIFIER, ///< A name starting with an upper-case letter.

  KW_CLS,
  KW_FUN,
  KW_COR,
  KW_SUP,
  KW_EXT,
  KW_MUT,
  KW_USE,
  KW_CMP,
  KW_LET,
  KW_TYPE,
  KW_SELF,
  KW_CASE,
  KW_OF,
  KW_LOOP,
  KW_IN,
  KW_TO,
  KW_ELSE,
  KW_GEN,
  KW_WITH,
  KW_RET,
  KW_EXIT,
  KW_SKIP,
  KW_IS,
  KW_AS,
  KW_OR,
  KW_AND,
  KW_NOT,
  KW_ASYNC,
  KW_TRUE,
  KW_FALSE,
  KW_RES,
  KW_AWAIT,
  KW_CAPS,
  KW_DYN,

  TK_EQ,
  TK_NE,
  TK_GT,
  TK_GE,
  TK_LT,
  TK_LE,
  TK_ADD,
  TK_SUB,
  TK_MUL,
  TK_DIV,
  TK_REM,
  TK_POW,
  TK_BIT_IOR,
  TK_BIT_XOR,
  TK_BIT_AND,
  TK_BIT_SHL,
  TK_BIT_SHR,
  TK_BIT_NOT,
  TK_ADD_ASSIGN,
  TK_SUB_ASSIGN,
  TK_MUL_ASSIGN,
  TK_DIV_ASSIGN,
  TK_REM_ASSIGN,
  TK_POW_ASSIGN,
  TK_BIT_IOR_ASSIGN,
  TK_BIT_XOR_ASSIGN,
  TK_BIT_AND_ASSIGN,
  TK_BIT_SHL_ASSIGN,
  TK_BIT_SHR_ASSIGN,
  TK_LEFT_PARENTHESIS,
  TK_RIGHT_PARENTHESIS,
  TK_LEFT_SQUARE_BRACKET,
  TK_RIGHT_SQUARE_BRACKET,
  TK_LEFT_CURLY_BRACE,
  TK_RIGHT_CURLY_BRACE,
  TK_QUESTION_MARK,
  TK_DOT,
  TK_DOUBLE_DOT,
  TK_COLON,
  TK_DOUBLE_COLON,
  TK_DEREF,
  TK_BORROW,
  TK_VERTICAL_BAR,
  TK_COMMA,
  TK_SEMICOLON,
  TK_ASSIGN,
  TK_ARROW_RIGHT,
  TK_UNDERSCORE,
  TK_EXCLAMATION_MARK,
  TK_NEWLINE, ///< Never a token of its own: what a missing line break is reported as.

  SP_UNKNOWN, ///< Text that is no token.
  SP_UNCLOSED, ///< The quote opening a string or character that is never closed.
  SP_EOF
};

/// A token as written: its kind, and where its text is in the source, in bytes.
/// Whitespace and comments are no tokens, so the token after says if there were
/// any.
SPP_EXP_CLS struct spp::lex::RawToken {
  SppTokenType Type;
  bool AfterBlank; ///< Whether whitespace or a comment comes before it.
  bool AfterNewline; ///< Whether a line break does.
  std::uint32_t Offset;
  std::uint32_t Length;
};

SPP_EXP_FUN constexpr auto spp::lex::TokToString(
  const SppTokenType token) noexcept -> StrView {
  switch (token) {
    case SppTokenType::KW_CLS: return "cls";
    case SppTokenType::KW_FUN: return "fun";
    case SppTokenType::KW_COR: return "cor";
    case SppTokenType::KW_SUP: return "sup";
    case SppTokenType::KW_EXT: return "ext";
    case SppTokenType::KW_MUT: return "mut";
    case SppTokenType::KW_USE: return "use";
    case SppTokenType::KW_CMP: return "cmp";
    case SppTokenType::KW_LET: return "let";
    case SppTokenType::KW_TYPE: return "type";
    case SppTokenType::KW_SELF: return "self";
    case SppTokenType::KW_CASE: return "case";
    case SppTokenType::KW_OF: return "of";
    case SppTokenType::KW_LOOP: return "loop";
    case SppTokenType::KW_IN: return "in";
    case SppTokenType::KW_TO: return "to";
    case SppTokenType::KW_ELSE: return "else";
    case SppTokenType::KW_GEN: return "gen";
    case SppTokenType::KW_WITH: return "with";
    case SppTokenType::KW_RET: return "ret";
    case SppTokenType::KW_EXIT: return "exit";
    case SppTokenType::KW_SKIP: return "skip";
    case SppTokenType::KW_IS: return "is";
    case SppTokenType::KW_AS: return "as";
    case SppTokenType::KW_OR: return "or";
    case SppTokenType::KW_AND: return "and";
    case SppTokenType::KW_NOT: return "not";
    case SppTokenType::KW_ASYNC: return "async";
    case SppTokenType::KW_TRUE: return "true";
    case SppTokenType::KW_FALSE: return "false";
    case SppTokenType::KW_RES: return "res";
    case SppTokenType::KW_AWAIT: return "await";
    case SppTokenType::KW_CAPS: return "caps";
    case SppTokenType::KW_DYN: return "dyn";
    case SppTokenType::TK_EQ: return "==";
    case SppTokenType::TK_NE: return "!=";
    case SppTokenType::TK_GT: return ">";
    case SppTokenType::TK_GE: return ">=";
    case SppTokenType::TK_LT: return "<";
    case SppTokenType::TK_LE: return "<=";
    case SppTokenType::TK_ADD: return "+";
    case SppTokenType::TK_SUB: return "-";
    case SppTokenType::TK_MUL: return "*";
    case SppTokenType::TK_DIV: return "/";
    case SppTokenType::TK_REM: return "%";
    case SppTokenType::TK_POW: return "**";
    case SppTokenType::TK_BIT_IOR: return "|";
    case SppTokenType::TK_BIT_XOR: return "^";
    case SppTokenType::TK_BIT_AND: return "&";
    case SppTokenType::TK_BIT_SHL: return "<<";
    case SppTokenType::TK_BIT_SHR: return ">>";
    case SppTokenType::TK_BIT_NOT: return "~";
    case SppTokenType::TK_ADD_ASSIGN: return "+=";
    case SppTokenType::TK_SUB_ASSIGN: return "-=";
    case SppTokenType::TK_MUL_ASSIGN: return "*=";
    case SppTokenType::TK_DIV_ASSIGN: return "/=";
    case SppTokenType::TK_REM_ASSIGN: return "%=";
    case SppTokenType::TK_POW_ASSIGN: return "**=";
    case SppTokenType::TK_BIT_IOR_ASSIGN: return "|=";
    case SppTokenType::TK_BIT_XOR_ASSIGN: return "^=";
    case SppTokenType::TK_BIT_AND_ASSIGN: return "&=";
    case SppTokenType::TK_BIT_SHL_ASSIGN: return "<<=";
    case SppTokenType::TK_BIT_SHR_ASSIGN: return ">>=";
    case SppTokenType::TK_LEFT_PARENTHESIS: return "(";
    case SppTokenType::TK_RIGHT_PARENTHESIS: return ")";
    case SppTokenType::TK_LEFT_SQUARE_BRACKET: return "[";
    case SppTokenType::TK_RIGHT_SQUARE_BRACKET: return "]";
    case SppTokenType::TK_LEFT_CURLY_BRACE: return "{";
    case SppTokenType::TK_RIGHT_CURLY_BRACE: return "}";
    case SppTokenType::TK_QUESTION_MARK: return "?";
    case SppTokenType::TK_DOT: return ".";
    case SppTokenType::TK_DOUBLE_DOT: return "..";
    case SppTokenType::TK_COLON: return ":";
    case SppTokenType::TK_DOUBLE_COLON: return "::";
    case SppTokenType::TK_DEREF: return "@";
    case SppTokenType::TK_BORROW: return "&";
    case SppTokenType::TK_VERTICAL_BAR: return "|";
    case SppTokenType::TK_COMMA: return ",";
    case SppTokenType::TK_SEMICOLON: return ";";
    case SppTokenType::TK_ASSIGN: return "=";
    case SppTokenType::TK_ARROW_RIGHT: return "->";
    case SppTokenType::TK_UNDERSCORE: return "_";
    case SppTokenType::TK_EXCLAMATION_MARK: return "!";
    case SppTokenType::TK_NEWLINE: return "\n";
    default: return "";
  }
}

/// A fixed token ("fun", "=", "[") inside an ast: its kind, and where it is.
/// Its text is its kind's spelling. Absent by default, which "nullptr" also
/// means, so an optional token reads as a null pointer does.
SPP_EXP_CLS class spp::lex::Token {
public:
  constexpr Token() noexcept = default;

  constexpr Token(std::nullptr_t) noexcept {
  }

  /// A token the compiler makes up, at the position of what it is made for.
  constexpr explicit Token(const SppTokenType kind, const std::size_t pos = 0) noexcept :
    _Bits(static_cast<std::uint64_t>(pos) << kPosShift | static_cast<std::uint64_t>(kind)) {
  }

  /// A token that is in the source.
  static constexpr auto Written(const SppTokenType kind, const std::size_t pos) noexcept -> Token {
    auto token = Token(kind, pos);
    token._Bits |= kWrittenBit;
    return token;
  }

  SPP_ATTR_NODISCARD constexpr auto Kind() const noexcept -> SppTokenType {
    return static_cast<SppTokenType>(_Bits & kKindMask);
  }

  SPP_ATTR_NODISCARD constexpr auto IsWritten() const noexcept -> bool {
    return (_Bits & kWrittenBit) != 0;
  }

  SPP_ATTR_NODISCARD constexpr auto PosStart() const noexcept -> std::size_t {
    return static_cast<std::size_t>(_Bits >> kPosShift);
  }

  SPP_ATTR_NODISCARD constexpr auto PosEnd() const noexcept -> std::size_t {
    return PosStart() + Text().length();
  }

  SPP_ATTR_NODISCARD constexpr auto Text() const noexcept -> StrView {
    return TokToString(Kind());
  }

  /// This token, or one of "kind" made up for it, at "pos", if it is absent.
  SPP_ATTR_NODISCARD constexpr auto Or(const SppTokenType kind, const std::size_t pos = 0) const noexcept -> Token {
    return *this ? *this : Token(kind, pos);
  }

  constexpr explicit operator bool() const noexcept {
    return Kind() != SppTokenType::SP_NO_TOK;
  }

  constexpr auto operator==(std::nullptr_t) const noexcept -> bool {
    return Kind() == SppTokenType::SP_NO_TOK;
  }

private:
  // The kind is the low 7 bits, then whether it is written, then the position.
  // Packed by hand, as MSVC does not pack bit-fields of different types.
  static constexpr auto kKindMask = std::uint64_t{0x7f};
  static constexpr auto kWrittenBit = std::uint64_t{0x80};
  static constexpr auto kPosShift = 8;
  static_assert(static_cast<std::uint64_t>(SppTokenType::SP_EOF) <= kKindMask, "SP_EOF is the last kind");

  std::uint64_t _Bits = 0;
};

static_assert(sizeof(spp::lex::Token) == 8);

/// A token whose text is its own (a name, a number, a string): the text, and
/// where it is. The text is a view into the file's, so only the parser holds
/// one. Absent as a "Token" is.
SPP_EXP_CLS struct spp::lex::Lexeme {
  std::size_t Pos = 0;
  StrView Text;

  constexpr Lexeme() noexcept = default;

  constexpr Lexeme(std::nullptr_t) noexcept {
  }

  constexpr Lexeme(const std::size_t pos, const StrView text) noexcept :
    Pos(pos), Text(text) {
  }

  SPP_ATTR_NODISCARD constexpr auto PosStart() const noexcept -> std::size_t {
    return Pos;
  }

  SPP_ATTR_NODISCARD constexpr auto PosEnd() const noexcept -> std::size_t {
    return Pos + Text.length();
  }

  constexpr explicit operator bool() const noexcept {
    return not Text.empty();
  }

  constexpr auto operator==(std::nullptr_t) const noexcept -> bool {
    return Text.empty();
  }
};

SPP_EXP_FUN auto spp::lex::BinaryOperatorOf(
  const StrView spelling) -> Opt<SppTokenType> {
  for (const auto token : {
         SppTokenType::TK_ADD, SppTokenType::TK_SUB,
         SppTokenType::TK_MUL, SppTokenType::TK_DIV,
         SppTokenType::TK_REM, SppTokenType::TK_BIT_XOR,
         SppTokenType::TK_BIT_IOR, SppTokenType::TK_BIT_AND,
         SppTokenType::TK_BIT_SHL, SppTokenType::TK_BIT_SHR,
         SppTokenType::TK_EQ, SppTokenType::TK_NE,
         SppTokenType::TK_LT, SppTokenType::TK_LE,
         SppTokenType::TK_GT, SppTokenType::TK_GE,
         SppTokenType::KW_AND, SppTokenType::KW_OR
       }) {
    if (TokToString(token) == spelling) { return token; }
  }
  return Nullopt;
}

SPP_EXP_FUN auto spp::lex::IsBoolYieldingOperator(
  const SppTokenType token) noexcept -> bool {
  switch (token) {
    case SppTokenType::TK_EQ:
    case SppTokenType::TK_NE:
    case SppTokenType::TK_LT:
    case SppTokenType::TK_LE:
    case SppTokenType::TK_GT:
    case SppTokenType::TK_GE:
    case SppTokenType::KW_AND:
    case SppTokenType::KW_OR: return true;
    default: return false;
  }
}
