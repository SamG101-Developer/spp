module;
#include <spp/macros.hpp>

export module spp.asts.char_literal_ast;
import spp.asts.ast_kind;
import spp.asts.literal_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(CharLiteralAst);
use(spp::asts, struct TypeAst);
use(spp::asts, struct TokenAst);
use(spp::analyse::scopes, struct TypeRef);

/// The char literal represents a 'a' literal, or a b'a' byte literal. This maps
/// to the "Char" type ("U8" for a byte literal), and lowers to the Char struct
/// wrapping a U32 unicode scalar (a raw byte for a byte literal).
SPP_EXP_CLS struct spp::asts::CharLiteralAst final : LiteralAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(CharLiteralAst);

  /// The optional "b" prefix, converting the char into a U8
  /// byte type.
  Unique<TokenAst> BytePrefix;

  /// The actual char represented by the literal.
  Unique<TokenAst> Val;

  explicit CharLiteralAst(
    decltype(BytePrefix) &&byte_prefix,
    decltype(Val) &&val);

  ~CharLiteralAst() override;

  /// Check both literals have (or lack) the byte prefix, and decode to the
  /// same code point, whatever escape they were written with.
  SPP_ATTR_NODISCARD auto EqualsCharLiteral(
    CharLiteralAst const &other) const -> Ordering override;

  /// Reverse hook to activate the char equality check from the other ast.
  SPP_ATTR_NODISCARD auto Equals(
    ExpressionAst const &other) const -> Ordering override;

  /// Check the literal holds exactly one character, and that a byte literal's
  /// fits in a byte.
  auto Stage7_AnalyseSemantics(
    ScopeManager &sm, CompilerMetaData &meta) -> void override;

  /// Emit the code point as a constant: a raw U8 for a byte literal, else the
  /// Char struct with the code point as its single field.
  auto Stage11_CodeGen(
    ScopeManager &sm, CompilerMetaData &meta,
    LlvmCtx &ctx) -> llvm::Value* override;

  /// The "Char" type, or "U8" with the byte prefix.
  auto InferType(
    ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  /// The type ref version of the standard type inference, for internal type
  /// logic which relies on TypeRef instantiations. Both types are answered
  /// directly, as they are precompiled.
  auto InferTypeRef(
    ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;

  /// The literal's decoded value: its code point, with the quotes removed and
  /// an escape sequence resolved.
  SPP_ATTR_NODISCARD auto CppVal() const -> std::uint32_t;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::CharLiteralAst)
