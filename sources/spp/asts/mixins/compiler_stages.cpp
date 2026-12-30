module;
#include <spp/macros.hpp>

module spp.asts.mixins.compiler_stages;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope_manager;
import spp.asts.ast;
import spp.codegen.llvm_ctx;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
spp::asts::mixins::CompilerStages::CompilerStages() = default;

spp::asts::mixins::CompilerStages::~CompilerStages() = default;

auto spp::asts::mixins::CompilerStages::PreProcess(
  Opt<Ast&>)
  -> void {
  // Default behaviour: no actions.
}

auto spp::asts::mixins::CompilerStages::DeclareNames(
  ScopeManager &,
  CompilerMetaData &)
  -> void {
  // Default behaviour: no actions.
}

auto spp::asts::mixins::CompilerStages::Analyse(
  ScopeManager &,
  CompilerMetaData &)
  -> void {
  // Default behaviour: no actions.
}

auto spp::asts::mixins::CompilerStages::CheckMemory(
  ScopeManager &,
  CompilerMetaData &)
  -> void {
  // Default behaviour: no actions.
}

auto spp::asts::mixins::CompilerStages::PreCodeGen(
  ScopeManager &,
  CompilerMetaData &,
  LlvmCtx &)
  -> llvm::Value* {
  // Default behaviour: no llvm generation => nullptr value returned,
  return nullptr;
}

auto spp::asts::mixins::CompilerStages::CodeGen(
  ScopeManager &,
  CompilerMetaData &,
  LlvmCtx &)
  -> llvm::Value* {
  // Default behaviour: no llvm generation => nullptr value returned,
  return nullptr;
}

SPP_MOD_END
