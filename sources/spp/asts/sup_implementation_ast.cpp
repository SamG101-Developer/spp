module;
#include <spp/macros.hpp>

module spp.asts.sup_implementation_ast;
import spp.asts.sup_member_ast;
import spp.asts.token_ast;
import spp.asts.utils.ast_utils;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

SPP_MOD_BEGIN
auto spp::asts::SupImplementationAst::NewEmpty() -> Unique<SupImplementationAst> {
  // Empty ast.
  return MakeUnique<SupImplementationAst>();
}

spp::asts::SupImplementationAst::~SupImplementationAst() = default;

auto spp::asts::SupImplementationAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<SupImplementationAst>(
    AstClone(TokL),
    AstCloneVec(Members),
    AstClone(TokR));
}

auto spp::asts::SupImplementationAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Shift to members (copy because function pre-processing edits this module's member).
  const auto members_ptrs = Members | genex::views::ptr | genex::to<Vec>();
  for (auto *m : members_ptrs) { m->Stage1_PreProcess(ctx); }
}

auto spp::asts::SupImplementationAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Stage2_GenTopLvlScopes(sm, meta); }
}

auto spp::asts::SupImplementationAst::Stage3_GenTopLvlAliases(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Stage3_GenTopLvlAliases(sm, meta); }
}

auto spp::asts::SupImplementationAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Stage4_ResolveDeclarations(sm, meta); }
}

auto spp::asts::SupImplementationAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Stage5_LoadSupScopes(sm, meta); }
}

auto spp::asts::SupImplementationAst::Stage6_PreAnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Stage6_PreAnalyseSemantics(sm, meta); }
}

auto spp::asts::SupImplementationAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Stage7_AnalyseSemantics(sm, meta); }
}

auto spp::asts::SupImplementationAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Stage8_CheckMemory(sm, meta); }
}

auto spp::asts::SupImplementationAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  // Forward to members.
  for (auto const &m : Members) { m->Stage10_PreCodeGen(sm, meta, ctx); }
  return nullptr;
}

auto spp::asts::SupImplementationAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  // Forward to members.
  for (auto const &m : Members) { m->Stage11_CodeGen(sm, meta, ctx); }
  return nullptr;
}

SPP_MOD_END
