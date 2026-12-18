module;
#include <spp/macros.hpp>

export module spp.asts.string_literal_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(StringLiteralAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);
use(spp::analyse::scopes, struct TypeRef);

/// The string literal represents a "..." literal, or a b"..." byte string. This
/// maps to the "&StrView" type ("&View[U8]" for a byte string), and lowers to a
/// constant global { ptr, length } view over the decoded bytes.
SPP_EXP_CLS struct spp::asts::StringLiteralAst final : LiteralAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(StringLiteralAst);

  /// The optional "b" prefix, converting the string into a
  /// byte string.
  Unique<TokenAst> BytePrefix;

  /// The string value represented by the literal.
  Unique<TokenAst> Val;

  explicit StringLiteralAst(
    decltype(BytePrefix) &&byte_prefix,
    decltype(Val) &&val);

  ~StringLiteralAst() override;

  /// Check both literals have (or lack) the byte prefix, and decode to the
  /// same value, whatever escapes they were written with.
  SPP_ATTR_NODISCARD auto EqualsStringLiteral(
    StringLiteralAst const &other) const -> Ordering override;

  /// Reverse hook to activate the string equality check from the other ast.
  SPP_ATTR_NODISCARD auto Equals(
    ExpressionAst const &other) const -> Ordering override;

  /// Emit the decoded bytes as a global string, and the view over them as a
  /// constant global of its own, rather than rebuilding it at every use.
  auto Stage11_CodeGen(
    ScopeManager *sm, CompilerMetaData *meta,
    LlvmCtx *ctx) -> llvm::Value* override;

  /// The "&StrView" type, or "&View[U8]" with the byte prefix; built and
  /// analysed once, and handed out as a copy.
  auto InferType(
    ScopeManager *sm, CompilerMetaData *meta) -> Shared<TypeAst> override;

  /// The type ref version of the standard type inference, for internal type
  /// logic which relies on TypeRef instantiations. "&StrView" is answered
  /// directly; "&View[U8]" goes through "InferType", which may instantiate it.
  auto InferTypeRef(
    ScopeManager *sm, CompilerMetaData *meta) -> TypeRef override;

  /// The literal's decoded value: its bytes with the quotes removed and the
  /// escape sequences resolved.
  SPP_ATTR_NODISCARD auto CppVal() const -> Str;

private:
  /// The literal's type ("&StrView", or "&View[U8]" for a byte string),
  /// analysed the first time it is asked: the same wherever it is read, so
  /// built once. Handed out as a copy, as callers modify what they are given.
  Shared<TypeAst> _Type;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::StringLiteralAst)
