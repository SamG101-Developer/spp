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

auto spp::asts::SupImplementationAst::PreProcess(
  Opt<Ast&> ctx) -> void {
  // Shift to members (copy because function pre-processing edits this module's member).
  const auto members_ptrs = Members | genex::views::ptr | genex::to<Vec>();
  for (auto *m : members_ptrs) { m->PreProcess(ctx); }
}

auto spp::asts::SupImplementationAst::DeclareNames(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->DeclareNames(sm, meta); }
}

auto spp::asts::SupImplementationAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->Analyse(sm, meta); }
}

auto spp::asts::SupImplementationAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Forward to members.
  for (auto const &m : Members) { m->CheckMemory(sm, meta); }
}

auto spp::asts::SupImplementationAst::PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  // Forward to members.
  for (auto const &m : Members) { m->PreCodeGen(sm, meta, ctx); }
  return nullptr;
}

auto spp::asts::SupImplementationAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  // Forward to members.
  for (auto const &m : Members) { m->CodeGen(sm, meta, ctx); }
  return nullptr;
}

SPP_MOD_END
