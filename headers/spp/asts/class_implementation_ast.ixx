module;
#include <spp/macros.hpp>

export module spp.asts.class_implementation_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.inner_scope_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(ClassImplementationAst);

SPP_EXP_CLS struct spp::asts::ClassImplementationAst final : InnerScopeAst<Unique<Ast>> {
  SPP_AST_KIND(ClassImplementationAst)

  static auto NewEmpty() -> Unique<ClassImplementationAst>;

  using InnerScopeAst::InnerScopeAst;

  ~ClassImplementationAst() override;

  SPP_ATTR_NODISCARD auto Clone() const -> Unique<Ast> override;

  auto PreProcess(Opt<Ast&> ctx) -> void override;

  auto DeclareNames(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;
};
