module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.asts.ast;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.symbols;
import spp.analyse.utils.body_facts;
import spp.analyse.utils.mem_utils;
import spp.analyse.utils.memory_state;
import spp.asts.expression_ast;
import spp.asts.identifier_ast;
import spp.asts.let_statement_initialized_ast;
import spp.asts.meta.compiler_meta_data;
import spp.codegen.llvm_ctx;
import spp.utils.ice;
import spp.utils.stats;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::codegen, LlvmCtx);

namespace spp::asts {
  /// Whether an "AstDuplicate" is cloning ("DuplicateGuard").
  static auto duplicating = false;
}

SPP_MOD_BEGIN
spp::asts::Ast::Ast() {
  // Never reset: some nodes (the common types) outlive a compile.
  static auto next_id = NodeId(0);
  _NodeId = next_id++;
  spp::utils::stats::Bump(spp::utils::stats::Counter::AstNodesCreated);
}

spp::asts::Ast::~Ast() = default;

auto spp::asts::Ast::_AsFailed(
  const Opt<Ast const&> self, const std::source_location raised_at) -> void {
  // Quote the node when there is one: its kind is what the
  // casting site got wrong.
  if (not self.has_value()) { Ice("a null ast cast as a kind it must be", raised_at); }
  Ice(*self, "an ast cast as a kind it is not", raised_at);
}

auto spp::asts::Ast::Clone() const -> Unique<Ast> {
  Ice(*this, "an ast that is never copied");
}

auto spp::asts::Ast::CloneShared() const -> Shared<Ast> {
  return nullptr;
}

auto spp::asts::Ast::ToString() const -> Str {
  return "a declaration";
}

auto spp::asts::Ast::Referred() const -> Ast* {
  return nullptr;
}

auto spp::asts::Ast::Size() const -> std::size_t {
  // The size is the difference between the two positions.
  return PosEnd() - PosStart();
}

auto spp::asts::Ast::AnkerlHash() const -> std::size_t {
  // Default hash is empty (0).
  return 0uz;
}

auto spp::asts::Ast::PreProcess(const Opt<Ast&> ctx) -> void {
  // Bind the context by default.
  _Ctx = ToPtr(ctx);
}

auto spp::asts::Ast::GetAstCtx() const -> Ast* {
  // Context getter.
  return _Ctx;
}

auto spp::asts::Ast::GetAstScope() const -> Scope* {
  // Scope getter.
  auto *const *const slot = const_cast<Ast*>(this)->_ScopeSlot();
  return slot != nullptr ? *slot : nullptr;
}

auto spp::asts::Ast::GetNodeId() const -> NodeId {
  // Node id getter.
  return _NodeId;
}

auto spp::asts::Ast::StandFor(Ast const &original) -> void {
  // A second occurrence is analysed for itself.
  if (duplicating) { return; }
  _NodeId = original._NodeId;
  if (auto *const scope = original.GetAstScope(); scope != nullptr) { SetAstScope(*scope); }
}

spp::asts::DuplicateGuard::DuplicateGuard() :
  _Outer(std::exchange(duplicating, true)) {
}

spp::asts::DuplicateGuard::~DuplicateGuard() {
  duplicating = _Outer;
}

auto spp::asts::Ast::SetAstCtx(const Opt<Ast&> ctx) -> void {
  // Context setter.
  _Ctx = ToPtr(ctx);
}

auto spp::asts::Ast::SetAstScope(Scope &scope) -> void {
  // Scope setter.
  if (auto **const slot = _ScopeSlot(); slot != nullptr) { *slot = &scope; }
}

auto spp::asts::Ast::_ScopeSlot() -> Scope** {
  return nullptr;
}

auto spp::asts::Ast::CheckMemory(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  using namespace spp::analyse::utils;
  const auto lowered = meta.Facts->Lowered.Find(*this);
  if (not lowered) { return; }
  for (auto const &let : lowered->First) { let->CheckMemory(sm, meta); }

  // An open pack used whole must hold every element first, of whatever length
  // it is, not just those the node names; and has moved them all after.
  for (auto const &pack : lowered->Whole) {
    mem_utils::ValidateSymbolMemory(*pack.Name, *this, sm, meta, {
      .CheckMoveFromBorrowedCtx = not pack.Borrows, .MarkMoves = false,
      .Dest = pack.Borrows ? mem_utils::MoveDest::kStaysInFrame : mem_utils::MoveDest::kEscapes});
  }
  if (lowered->Node != nullptr) { lowered->Node->CheckMemory(sm, meta); }
  for (auto const &pack : lowered->Whole) {
    if (not pack.Moves) { continue; }
    auto *const held = sm.CurrentScope->FindVarSymbol(FromPtr(pack.Name.get()));
    memory_state::StateOf(*sm.CurrentScope, *held).MovedBy(*this);
  }
}

auto spp::asts::Ast::CodeGen(
  ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx) -> llvm::Value* {
  const auto lowered = meta.Facts->Lowered.Find(*this);
  if (not lowered) { return nullptr; }
  for (auto const &let : lowered->First) { let->CodeGen(sm, meta, ctx); }
  return lowered->Node != nullptr ? lowered->Node->CodeGen(sm, meta, ctx) : nullptr;
}

auto spp::asts::Ast::QueryCompTime(
  ScopeManager &sm, CompilerMetaData &meta) -> void {
  if (const auto lowered = meta.Facts->Lowered.Find(*this)) {
    for (auto const &let : lowered->First) { let->QueryCompTime(sm, meta); }
    if (lowered->Node != nullptr) { lowered->Node->QueryCompTime(sm, meta); }
    return;
  }

  // Default behaviour: this AST does not support
  // comptime resolution, so throw an error.
  using namespace spp::analyse::errors;
  Raise<SppInvalidCompTimeOperationError>(ERR_ARGS(*this));
}

SPP_MOD_END
