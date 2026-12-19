module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

export module spp.asts.integer_literal_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(IntegerLiteralAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

/// An integer literal, with an optional sign and digits in any
/// base ("0x", "0o", "0b" prefixes). The type can be given with
/// a postfix type annotation, such as "_u8" or "_s64"; no
/// postfix defaults the type to "s32".
SPP_EXP_CLS struct spp::asts::IntegerLiteralAst final : LiteralAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(IntegerLiteralAst);

  /// The optional sign token, either "+" or "-". No sign
  /// means the integer is positive.
  Unique<TokenAst> TokSign;

  /// The token holding the integer value in the source code.
  Unique<TokenAst> Val;

  /// The optional type annotation ("u64"), empty for the
  /// default ("TypeOrDefault").
  Str Type;

  /// The postfix tag as written ("uz" of "0_uz"), where the
  /// literal ends; null for one written without, or built in code.
  Unique<TokenAst> TokSuffix;

  explicit IntegerLiteralAst(
    decltype(TokSign) &&tok_sign,
    decltype(Val) &&val,
    Str &&type,
    decltype(TokSuffix) &&tok_suffix);

  ~IntegerLiteralAst() override;

  /// Check the value and type are equal with the corresponding
  /// value and type of the other integer literal. The values
  /// are compared, not their spelling ("0x10" equals "16").
  SPP_ATTR_NODISCARD auto EqualsIntegerLiteral(
    IntegerLiteralAst const &other) const -> Ordering override;

  /// Reverse hook to activate the integer equality check
  /// from the other ast.
  SPP_ATTR_NODISCARD auto Equals(
    ExpressionAst const &other) const -> Ordering override;

  /// Fix the type to its default if none was written, and
  /// check the value is one the type can hold.
  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Generate an LLVM constant integer of the type's width
  /// ("ApVal" is already at it).
  auto Stage11_CodeGen(
    ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* override;

  /// The type the suffix names, as written ("S32"), not as the
  /// instance the alias stands for.
  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  /// The type the suffix names, "S32" for one written without.
  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// The value as a native unsigned integer ("ApVal"): for a
  /// shift's amount or a mask, which fit one.
  template <typename T> requires std::is_unsigned_v<T>
  auto CppVal() const -> T;

  /// Whether a "-" is written before the digits.
  SPP_ATTR_NODISCARD auto IsNegative() const -> bool;

  /// The value of this literal at its type's width, read as the
  /// type's signedness says ("utils::numbers::IntResult"). Only
  /// for a literal its type can hold ("OverflowText").
  SPP_ATTR_NODISCARD auto ApVal() const -> llvm::APInt const&;

  /// The exact value as decimal text, when the type cannot hold
  /// it ("300" for "300_u8", or a comp-time result that does not
  /// fit); nothing for a value the type holds. "ValidateBounds"
  /// rejects such a literal.
  SPP_ATTR_NODISCARD auto OverflowText() const -> Opt<Str>;

  /// The type's suffix, "s32" for one written without: what
  /// analysis gives it, and what it is keyed by before then.
  SPP_ATTR_NODISCARD auto TypeOrDefault() const -> Str;

  /// Build a literal of the given type carrying a value of it,
  /// or the exact value as text if the type cannot hold it,
  /// with the sign as its own token. Not rejected here - what
  /// produced it has no scope to report an error against - so
  /// a caller that can compute an out of range value pairs this
  /// with "ValidateBounds".
  static auto FromApVal(
    Expected<llvm::APInt, Str> const &value, Str const &type) -> Unique<IntegerLiteralAst>;

  /// Raise if this literal's value is one its type cannot
  /// hold. A written literal is checked when it is analysed;
  /// one that comp-time arithmetic produced is checked where
  /// that arithmetic is invoked from.
  auto ValidateBounds(
    Ast const &owner) const -> void;

private:
  /// The precompiled type this literal's suffix names ("S32"
  /// for "1", "U8" for "1_u8").
  auto _PrecompiledType(
    ScopeManager &sm) const -> TypeAst const&;

  /// The digits and sign as one string, underscores removed
  /// ("-0x1F" for "-0x_1F"), for "StrToApInt".
  auto _SignedText() const -> Str;

  /// The value, or the exact text of one the type cannot hold,
  /// read from the tokens once ("_Read").
  auto _Read() const -> Expected<llvm::APInt, Str> const&;

  /// "_Read", read from the tokens once: a literal's tokens are
  /// never changed, and keying and folding read it often. Not
  /// copied with the literal: a clone reads its own.
  mutable Opt<Expected<llvm::APInt, Str>> _ApVal;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::IntegerLiteralAst)
