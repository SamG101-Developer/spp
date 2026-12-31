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
  // A member that an earlier one, or an earlier stage, "poisoned" (via the
  // "report" method) is not run again.
  namespace sink = spp::analyse::errors::diagnostic_sink;
  if (sink::IsEnabled() and sink::IsPoisoned(member)) { return false; }
  return sink::Recover(member, [&] { check(&member); });
}

SPP_MOD_BEGIN
spp::asts::ModuleImplementationAst::ModuleImplementationAst(
  decltype(Members) &&members) :
  Members(std::move(members)) {
}

spp::asts::ModuleImplementationAst::~ModuleImplementationAst() = default;

auto spp::asts::ModuleImplementationAst::AppendPrelude(
  Vec<Unique<Ast>> &&lines) -> void {
  _Written = Pair(PosStart(), PosEnd());
  Members.append_range(genex::views::move(lines));
}

auto spp::asts::ModuleImplementationAst::PosStart() const -> std::size_t {
  // Use the first member.
  if (_Written.has_value()) { return _Written->first; }
  return Members.empty() ? 0 : Members.front()->PosStart();
}

auto spp::asts::ModuleImplementationAst::PosEnd() const -> std::size_t {
  // Use the last member.
  if (_Written.has_value()) { return _Written->second; }
  return Members.empty() ? 0 : Members.back()->PosEnd();
}

auto spp::asts::ModuleImplementationAst::ToString() const -> Str {
  SPP_STRING_START;
  SPP_STRING_EXTEND(Members, "\n");
  SPP_STRING_END;
}

auto spp::asts::ModuleImplementationAst::PreProcess(
  Opt<Ast&> ctx) -> void {
  // Shift to members (copy because function pre-processing
  // edits this module's member).
  const auto members_ptrs = Members | genex::views::ptr | genex::to<Vec>();
  for (auto *member : members_ptrs) { member->PreProcess(ctx); }
}

auto spp::asts::ModuleImplementationAst::DeclareNames(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) { member->DeclareNames(sm, meta); }
}

auto spp::asts::ModuleImplementationAst::Analyse(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) {
    CheckMember(*member, [&](auto *m) { m->Analyse(sm, meta); });
  }

  // What the module itself holds - its own declarations,
  // and everything imported into it - which can be named
  // anywhere in the file.
  if (lsp::resolution_index::IsEnabled()) {
    lsp::resolution_index::RecordScopeOf(*this, sm, true);
  }
}

auto spp::asts::ModuleImplementationAst::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  // Shift to members.
  for (auto const &member : Members) {
    CheckMember(*member, [&](auto *m) { m->CheckMemory(sm, meta); });
  }
}

auto spp::asts::ModuleImplementationAst::PreCodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Shift to members.
  for (auto const &member : Members) { member->PreCodeGen(sm, meta, ctx); }
  return nullptr;
}

auto spp::asts::ModuleImplementationAst::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* {
  // Shift to members.
  for (auto const &member : Members) { member->CodeGen(sm, meta, ctx); }
  return nullptr;
}

SPP_MOD_END
