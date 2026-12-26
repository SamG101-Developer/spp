module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.module_implementation_ast;
import spp.analyse.errors.diagnostic_sink;
import spp.analyse.errors.semantic_error;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.asts.ast;
import spp.asts.module_member_ast;
import spp.asts.sup_prototype_extension_ast;
import spp.asts.utils.ast_utils;
import spp.codegen.llvm_ctx;
import spp.lsp.resolution_index;
import genex;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// For the normal caller, once we get an error, we raise it
  /// and stop the compiler execution. If the sink is enabled
  /// however, this is for the IDEA plugin's indexing, so we
  /// store the error in the sink against the member, which
  /// "poisons" it so every later stage skips it, allowing
  /// multiple errors, from different members, to show at once.
  /// Answers whether the member ran without an error.
  template <typename F>
  static auto CheckMember(Ast &member, F &&check) -> bool;
}

template <typename F>
auto spp::asts::CheckMember(Ast &member, F &&check) -> bool {
  using namespace spp::analyse::errors;
  namespace sink = diagnostic_sink;
  // Normal behaviour: run the member, an error stops execution,
  // displays the error and terminates the compiler.
  if (not sink::IsEnabled()) {
    check(&member);
    return true;
  }

  // A member that an earlier stage "poisoned" (via the "report"
  // method) is not run again.
  if (sink::IsPoisoned(member)) { return false; }

  // Otherwise, try to run the check for the member, and if it
  // raises an error, then report it to the sink.
  try {
    check(&member);
    return true;
  }
  catch (SemanticError const &e) {
    sink::Report(e, member);
    return false;
  }
}

SPP_MOD_BEGIN
spp::asts::ModuleImplementationAst::ModuleImplementationAst(
  decltype(Members) &&members) :
  Members(std::move(members)) {
}

spp::asts::ModuleImplementationAst::~ModuleImplementationAst() = default;

auto spp::asts::ModuleImplementationAst::PosStart() const -> std::size_t {
  // Use the first member.
  return Members.empty() ? 0 : Members.front()->PosStart();
}

auto spp::asts::ModuleImplementationAst::PosEnd() const -> std::size_t {
  // Use the last member.
  return Members.empty() ? 0 : Members.back()->PosEnd();
}

auto spp::asts::ModuleImplementationAst::Clone() const -> Unique<Ast> {
  // Clone all the members of the ast.
  return MakeUnique<ModuleImplementationAst>(
    AstCloneVec(Members));
}

auto spp::asts::ModuleImplementationAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Members, "\n");
  SPP_STRING_END;
}

auto spp::asts::ModuleImplementationAst::Stage1_PreProcess(
  Opt<Ast&> ctx) -> void {
  // Shift to members (copy because function pre-processing
  // edits this module's member).
  const auto members_ptrs = Members | genex::views::ptr | genex::to<Vec>();
  for (auto *member : members_ptrs) { member->Stage1_PreProcess(ctx); }
}

auto spp::asts::ModuleImplementationAst::Stage2_GenTopLvlScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) { member->Stage2_GenTopLvlScopes(sm, meta); }
}

auto spp::asts::ModuleImplementationAst::Stage3_GenTopLvlAliases(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) { member->Stage3_GenTopLvlAliases(sm, meta); }
}

auto spp::asts::ModuleImplementationAst::Stage4_ResolveDeclarations(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) { member->Stage4_ResolveDeclarations(sm, meta); }
}

auto spp::asts::ModuleImplementationAst::Stage5_LoadSupScopes(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) { member->Stage5_LoadSupScopes(sm, meta); }
}

auto spp::asts::ModuleImplementationAst::Stage6_PreAnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) {
    CheckMember(*member, [&](auto *m) { m->Stage6_PreAnalyseSemantics(sm, meta); });
  }
}

auto spp::asts::ModuleImplementationAst::Stage7_AnalyseSemantics(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) {
    CheckMember(*member, [&](auto *m) { m->Stage7_AnalyseSemantics(sm, meta); });
  }

  // What the module itself holds - its own declarations,
  // and everything imported into it - which can be named
  // anywhere in the file.
  if (lsp::resolution_index::IsEnabled()) {
    lsp::resolution_index::RecordScopeOf(*this, sm, true);
  }
}

auto spp::asts::ModuleImplementationAst::Stage8_CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) {
    CheckMember(*member, [&](auto *m) { m->Stage8_CheckMemory(sm, meta); });
  }
}

auto spp::asts::ModuleImplementationAst::Stage10_PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Shift to members.
  for (auto const &member : Members) { member->Stage10_PreCodeGen(sm, meta, ctx); }
  return nullptr;
}

auto spp::asts::ModuleImplementationAst::Stage11_CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Shift to members.
  for (auto const &member : Members) { member->Stage11_CodeGen(sm, meta, ctx); }
  return nullptr;
}

auto spp::asts::ModuleImplementationAst::CheckExtensionMembers(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Check the members of each extension block against its super
  // class.
  for (auto const &member : Members) {
    if (const auto ext = member->To<SupPrototypeExtensionAst>()) {
      CheckMember(*member, [&](auto *) { ext->CheckExtensionMembers(sm, meta); });
    }
  }
}

SPP_MOD_END
