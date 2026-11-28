module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

export module spp.asts.integer_literal_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.asts.type_ast;
import spp.codegen.llvm_ctx;
import spp.lex.tokens;
import spp.utils.numbers;
import spp.utils.traits;
import spp.utils.types;
import llvm;
import std;
import sys;
import numex.big_int;

use_common(IntegerLiteralAst);
use(spp::analyse::scopes, class Scope);
use(spp::asts, struct TokenAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::analyse::scopes, struct TypeSymbol);

use_alias(spp::asts, TypeAst);

SPP_EXP_CLS struct spp::asts::IntegerLiteralAst final : LiteralAst {

  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(IntegerLiteralAst);

  /// The optional sign token, either "+" or "-". No sign
  /// means the integer is positive.
  Unique<TokenAst> TokSign;

  /// The token holding the integer value in the source code.
  Unique<TokenAst> Val;

  /// The raw type of the integer literal, from its postfix
  /// tag, like "i32" or "u64".
  Str Type;

  /// The postfix tag as written ("uz" of "0_uz"), where the literal
  /// ends; null for one written without, or built in code.
  Unique<TokenAst> TokSuffix;

  IntegerLiteralAst(
    decltype(TokSign) &&tok_sign,
    decltype(Val) &&val,
    Str &&type,
    decltype(TokSuffix) &&tok_suffix = nullptr);

  ~IntegerLiteralAst() override;

  SPP_ATTR_NODISCARD auto EqualsIntegerLiteral(IntegerLiteralAst const &) const -> Ordering override;

  SPP_ATTR_NODISCARD auto Equals(ExpressionAst const &other) const -> Ordering override;

  auto Stage7_AnalyseSemantics(ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto Stage11_CodeGen(ScopeManager *sm, CompilerMetaData *meta, codegen::LlvmCtx *ctx) -> llvm::Value* override;

  auto EvaluateCompTime(
    ScopeManager *sm, CompilerMetaData *meta) -> void override;

  auto InferType(
    ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  auto InferTypeRef(
    ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;

  template <typename T> requires spp::utils::traits::integral<T>
  auto CppVal() const -> T;

  /// The exact value of this literal, at whatever width it
  /// takes. Comp-time arithmetic works in this rather than in
  /// a fixed-width C++ type, so a result which does not fit
  /// is one the compiler can see and reject, rather than one
  /// that silently wrapped on the way out.
  SPP_ATTR_NODISCARD auto BigVal() const -> numex::BigInt;

  /// The type's suffix, "s32" for one written without: what
  /// analysis gives it, and what it is keyed by before then.
  SPP_ATTR_NODISCARD auto TypeOrDefault() const -> Str;

  /// Build a literal of the given type carrying an exact
  /// value, with the sign as its own token. The value is not
  /// range checked here - what produced it has no scope to
  /// report an error against - so a caller that can compute
  /// an out of range value pairs this with "ValidateBounds".
  static auto FromBigVal(numex::BigInt const &value, Str const &type) -> Unique<IntegerLiteralAst>;

  /// Raise if this literal's value is one its type cannot
  /// hold. A written literal is checked when it is analysed;
  /// one that comp-time arithmetic produced is checked where
  /// that arithmetic is invoked from.
  auto ValidateBounds(Ast const &owner) const -> void;

private:
  /// The precompiled type this literal's suffix names ("S32" for "1", "U8" for "1_u8").
  auto _PrecompiledType(ScopeManager *sm) const -> TypeAst const&;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::IntegerLiteralAst)
