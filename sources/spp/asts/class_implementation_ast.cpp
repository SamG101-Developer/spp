module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.class_implementation_ast;
import spp.analyse.scopes.scope_manager;
import spp.asts.token_ast;
import spp.asts.utils.ast_utils;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::ClassImplementationAst::NewEmpty() -> Unique<ClassImplementationAst> {
  // Empty AST.
  return MakeUnique<ClassImplementationAst>();
}

spp::asts::ClassImplementationAst::~ClassImplementationAst() = default;

auto spp::asts::ClassImplementationAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ClassImplementationAst>(
    AstClone(TokL),
    AstCloneVec(Members),
    AstClone(TokR));
}

auto spp::asts::ClassImplementationAst::PreProcess(
  Opt<Ast&> ctx) -> void {
  // Preprocess members.
  for (auto const &m : Members) { m->PreProcess(ctx); }
}

auto spp::asts::ClassImplementationAst::DeclareNames(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Generate scopes for each member.
  for (auto const &m : Members) { m->DeclareNames(sm, meta); }
}

auto spp::asts::ClassImplementationAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Analyse semantics for each member.
  for (auto const &m : Members) { m->Analyse(sm, meta); }
}

auto spp::asts::ClassImplementationAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check memory for each member.
  for (auto const &m : Members) { m->CheckMemory(sm, meta); }
}

auto spp::asts::ClassImplementationAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Generate code for each member.
  for (auto const &m : Members) { m->CodeGen(sm, meta, ctx); }
  return nullptr;
}

SPP_MOD_END
