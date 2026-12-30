module;
#include <spp/macros.hpp>
#include <spp/analyse/macros.hpp>

module spp.analyse.utils.on_demand;
import spp.analyse.errors.semantic_error;
import spp.analyse.errors.semantic_error_builder;
import spp.analyse.scopes.scope;
import spp.analyse.scopes.scope_manager;
import spp.analyse.scopes.scope_tree;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.meta.compiler_meta_data;
import spp.utils.ice;
import spp.utils.ptr;
import spp.utils.types;
import std;

MSVC_DEVCOM_11179619_IMPL_UNIT_USING_DECL
use_alias(spp::analyse::scopes, Scope);
use_alias(spp::analyse::scopes, ScopeManager);
use_alias(spp::analyse::scopes, ScopeTree);
use_alias(spp::asts, Ast);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, TypeDepth);

namespace spp::analyse::utils::on_demand {
  /// What "TreeToQuery" gives.
  static thread_local ScopeTree *tree_to_query = nullptr;
}

auto spp::analyse::utils::on_demand::StartQueryingOnRead(ScopeTree &tree) -> void {
  tree_to_query = &tree;
}

auto spp::analyse::utils::on_demand::StopQueryingOnRead() -> void {
  tree_to_query = nullptr;
}

auto spp::analyse::utils::on_demand::TreeToQuery() -> Opt<ScopeTree&> {
  return FromPtr(tree_to_query);
}

auto spp::analyse::utils::on_demand::CanReadSups() -> bool {
  return static_cast<bool>(Scope::OnSupScopesRead);
}

auto spp::analyse::utils::on_demand::WaitForReading() -> void {
  const auto tree = TreeToQuery();
  if (CanReadSups() or not tree.has_value() or tree->RunningParts.empty()) {
    Ice("nothing being worked out can wait for super scopes to be read");
  }
  throw NotYet();
}

SPP_MOD_BEGIN
auto spp::analyse::utils::on_demand::DeclPart::Reach(
  ScopeManager const &sm, const FuncRef<void()> analyse) -> void {
  if (_Progress == Progress::kRunning) { Ice("a walk reached a declaration's part while it was being analysed"); }
  if (_Progress != Progress::kDone) { _Run(nullptr, sm, analyse); }
}

auto spp::analyse::utils::on_demand::DeclPart::Query(
  Ast const &site, Opt<Scope&> in, ScopeManager const &sm, CompilerMetaData const &meta, const TypeDepth depth,
  FuncRef<void(ScopeManager &, CompilerMetaData &)> analyse) -> void {
  IMPORT_UTILS;
  if (_Progress == Progress::kDone) { return; }
  RaiseIf<SppCompTimeConstantError>(_Progress == Progress::kFailed, ERR_ARGS(site));

  RequireNotRunning(site, sm);

  auto tm = sm.NewManagerAt(in);
  auto own_meta = CompilerMetaData();
  own_meta.Depth = depth;
  own_meta.IsTestHarness = meta.IsTestHarness;
  _Run(&site, sm, [&] { analyse(tm, own_meta); });
}

auto spp::analyse::utils::on_demand::DeclPart::HasBegun() const -> bool {
  return _Progress != Progress::kPending;
}

auto spp::analyse::utils::on_demand::DeclPart::IsRunning() const -> bool {
  return _Progress == Progress::kRunning;
}

auto spp::analyse::utils::on_demand::DeclPart::IsDone() const -> bool {
  return _Progress == Progress::kDone;
}

auto spp::analyse::utils::on_demand::DeclPart::HasFailed() const -> bool {
  return _Progress == Progress::kFailed;
}

auto spp::analyse::utils::on_demand::DeclPart::RequireNotRunning(
  Ast const &site, ScopeManager const &sm) const -> void {
  IMPORT_UTILS;
  if (_Progress != Progress::kRunning) { return; }

  // Everything asked for since this began is on the way back to it.
  auto queried_at = Vec<Ast const*>();
  auto const &running = sm.Tree().RunningParts;
  for (auto i = running.size(); i-- > 0 and running[i].Part != this;) {
    if (running[i].Site != nullptr) { queried_at.insert(queried_at.begin(), running[i].Site); }
  }
  Raise<SppCompTimeConstantError>(ERR_ARGS(site, queried_at));
}

auto spp::analyse::utils::on_demand::DeclPart::PutOff() -> void {
  _Progress = Progress::kPending;
}

auto spp::analyse::utils::on_demand::DeclPart::_Run(
  Ast const *const site, ScopeManager const &sm, const FuncRef<void()> analyse) -> void {
  // Failed until it is done: an error leaves it so.
  struct Guard {
    DeclPart &Part;
    Vec<Running> &Chain;
    Progress Ended = Progress::kFailed;
    ~Guard() {
      Part._Progress = Ended;
      Chain.pop_back();
    }
  };
  auto &chain = sm.Tree().RunningParts;
  chain.emplace_back(Running{this, site});
  _Progress = Progress::kRunning;
  auto guard = Guard{*this, chain};
  try {
    analyse();
    guard.Ended = Progress::kDone;
  }
  catch (NotYet const &) {
    // Whatever asked for this needs it, so waits as well.
    guard.Ended = Progress::kPending;
    if (chain.size() > 1) { throw; }
  }
}

SPP_MOD_END
