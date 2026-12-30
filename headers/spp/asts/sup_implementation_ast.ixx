module;
#include <spp/macros.hpp>

export module spp.asts.sup_implementation_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.inner_scope_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_alias(spp::asts, Ast);

use_common(SupImplementationAst);

SPP_EXP_CLS struct spp::asts::SupImplementationAst final : InnerScopeAst<Unique<Ast>> {
  SPP_AST_KIND(SupImplementationAst)

  static auto NewEmpty() -> Unique<SupImplementationAst>;

  using InnerScopeAst::InnerScopeAst;

  ~SupImplementationAst() override;

  SPP_ATTR_NODISCARD auto Clone() const -> Unique<Ast> override;

  auto PreProcess(Opt<Ast&> ctx) -> void override;

  auto DeclareNames(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;
};
