module;
#include <spp/macros.hpp>

export module spp.asts.held_value_ast;
import spp.asts.ast_kind;
import spp.asts.expression_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(HeldValueAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct TypeAst);

/// A value, as the type it is held as: "None" read in place of a parameter
/// that is an "Opt[U32]", where "None" on its own is only a "None"
/// ("comp_generics::HeldAs"). Never written, so it prints as its value.
SPP_EXP_CLS struct spp::asts::HeldValueAst final : ExpressionAst {
  SPP_AST_KEY_FUNCTIONS(HeldValueAst);

  /// The value, of a type that goes into "Type".
  Unique<ExpressionAst> Value;

  /// What it is held as.
  Shared<TypeAst> Type;

  explicit HeldValueAst(
    decltype(Value) &&value,
    decltype(Type) type);

  ~HeldValueAst() override;

  /// The value alone, inside any parentheses or other holding.
  SPP_ATTR_NODISCARD auto Bare() const -> ExpressionAst&;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto QueryCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto InferType(ScopeManager &sm, CompilerMetaData &meta) -> Shared<TypeAst> override;

  auto InferTypeRef(ScopeManager &sm, CompilerMetaData &meta) -> TypeRef override;
};
