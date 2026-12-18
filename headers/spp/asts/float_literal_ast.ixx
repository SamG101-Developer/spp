module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

export module spp.asts.float_literal_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(FloatLiteralAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

/// A floating-point literal, with an optional sign, an integer
/// part, a decimal point, and a fractional part. The type can be
/// given with a postfix type annotation, such as "_f32" or
/// "_f64"; no postfix defaults the type to "f32".
SPP_EXP_CLS struct spp::asts::FloatLiteralAst final : LiteralAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(FloatLiteralAst);

  /// The optional sign token, either "+" or "-". No sign
  /// means the float is positive.
  Unique<TokenAst> TokSign;

  /// The integer part, before the decimal point. It is required
  /// (".1" is not a valid float literal).
  Unique<TokenAst> IntVal;

  /// The decimal point token, separating the integer part from
  /// the fractional part.
  Unique<TokenAst> TokDot;

  /// The fractional part, after the decimal point. It is required
  /// ("1." is not a valid float literal).
  Unique<TokenAst> FracVal;

  /// The optional type annotation ("f64"), empty for the
  /// default ("TypeOrDefault").
  Str Type;

  /// The postfix tag as written ("f32" of "1.5_f32"), where the
  /// literal ends; null for one written without, or built in code.
  Unique<TokenAst> TokSuffix;

  /// What comp-time arithmetic gave, when no constant can hold
  /// it: a NaN or an infinity. The literal's own digits are then
  /// meaningless, and "ValidateBounds" rejects it; a compile-time
  /// float is always finite, as a checked float operation's
  /// result is at run time.
  enum class NonFiniteKind : std::uint8_t { None, NaN, Infinity };
  NonFiniteKind NonFinite = NonFiniteKind::None;

  explicit FloatLiteralAst(
    decltype(TokSign) &&tok_sign,
    decltype(IntVal) &&int_val,
    decltype(TokDot) &&tok_dot,
    decltype(FracVal) &&frac_val,
    Str &&type,
    decltype(TokSuffix) &&tok_suffix);

  ~FloatLiteralAst() override;

  /// Check the value and type are equal with the corresponding
  /// value and type of the other float literal. The values are
  /// compared bitwise, not their spelling ("1.50" equals "1.5",
  /// "-0.0" does not equal "0.0").
  SPP_ATTR_NODISCARD auto EqualsFloatLiteral(
    FloatLiteralAst const &other) const -> Ordering override;

  /// Reverse hook to activate the float equality check
  /// from the other ast.
  SPP_ATTR_NODISCARD auto Equals(
    ExpressionAst const &other) const -> Ordering override;

  /// Fix the type to its default if none was written, check
  /// the type exists on this target, and check the value is one
  /// the type can hold.
  auto Stage7_AnalyseSemantics(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  /// Generate an LLVM constant float of the type's format (the
  /// bits as an integer for a format LLVM has no float for).
  auto Stage11_CodeGen(
    ScopeManager *sm, CompilerMetaData *meta, LlvmCtx *ctx) -> llvm::Value* override;

  /// The type the suffix names, as written ("F32"), not as the
  /// instance the alias stands for.
  auto InferType(
    ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  /// The type the suffix names, "F32" for one written without.
  auto InferTypeRef(
    ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;

  /// Whether a "-" is written before the digits.
  SPP_ATTR_NODISCARD auto IsNegative() const -> bool;

  /// The value in its type's format (or "format", a float
  /// suffix), as its text rounds at run time ("utils::numbers"),
  /// the sign of a zero kept. What comp-time arithmetic, keys,
  /// bounds and codegen read.
  SPP_ATTR_NODISCARD auto ApVal(
    StrView format = {}) const -> llvm::APFloat;

  /// The type's suffix, "f32" for one written without: what
  /// analysis gives it, and what it is keyed by before then.
  SPP_ATTR_NODISCARD auto TypeOrDefault() const -> Str;

  /// Build a literal of the given type carrying a value in that
  /// type's format, with the sign as its own token, kept on a
  /// zero too. One no constant can hold (an infinity or a NaN)
  /// is marked so ("NonFinite"), for the caller to reject with
  /// "ValidateBounds".
  static auto FromApVal(
    llvm::APFloat const &value, Str const &type) -> Unique<FloatLiteralAst>;

  /// Raise if this literal's value is one its type cannot hold. A
  /// written literal is checked when it is analysed; one that
  /// comp-time arithmetic produced is checked where that
  /// arithmetic is invoked from.
  auto ValidateBounds(
    Ast const &owner) const -> void;

private:
  /// The precompiled type this literal's suffix names ("F32"
  /// for "1.0", "F16" for "1.0_f16").
  auto _PrecompiledType(
    ScopeManager *sm) const -> TypeAst const&;

  /// The value as decimal text, signed ("-1.5" for "-1.5_f64").
  auto _SignedText() const -> Str;

  /// "ApVal" in the type's own format, read from the tokens
  /// once: a literal's tokens are never changed, and comp-time
  /// arithmetic reads it often. Not copied with the literal: a
  /// clone reads its own.
  mutable Opt<llvm::APFloat> _ApVal;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::FloatLiteralAst)
