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
use_alias(spp::asts::meta, CompilerStage);

namespace spp::analyse::utils::on_demand {
  /// What "TreeToAsk" gives.
  static thread_local ScopeTree *tree_to_ask = nullptr;
}

auto spp::analyse::utils::on_demand::StartAskingOnRead(ScopeTree &tree) -> void {
  tree_to_ask = &tree;
}

auto spp::analyse::utils::on_demand::StopAskingOnRead() -> void {
  tree_to_ask = nullptr;
}

auto spp::analyse::utils::on_demand::TreeToAsk() -> Opt<ScopeTree&> {
  return FromPtr(tree_to_ask);
}

SPP_MOD_BEGIN
auto spp::analyse::utils::on_demand::DeclPart::Reach(
  ScopeManager const &sm, const FuncRef<void()> analyse) -> void {
  if (_Progress == Progress::kRunning) { Ice("a walk reached a declaration's part while it was being analysed"); }
  if (_Progress != Progress::kDone) { _Run(nullptr, sm, analyse); }
}

auto spp::analyse::utils::on_demand::DeclPart::Ask(
  Ast const &site, Opt<Scope&> in, ScopeManager const &sm, CompilerMetaData const &meta, const CompilerStage stage,
  FuncRef<void(ScopeManager &, CompilerMetaData &)> analyse) -> void {
  IMPORT_UTILS;
  if (_Progress == Progress::kDone) { return; }
  RaiseIf<SppCompTimeConstantError>(_Progress == Progress::kFailed, ERR_ARGS(site));

  if (_Progress == Progress::kRunning) {
    // Everything asked for since this began is on the way back to it.
    auto asked_at = Vec<Ast const*>();
    auto const &running = sm.Tree().RunningParts;
    for (auto i = running.size(); i-- > 0 and running[i].Part != this;) {
      if (running[i].Site != nullptr) { asked_at.insert(asked_at.begin(), running[i].Site); }
    }
    Raise<SppCompTimeConstantError>(ERR_ARGS(site, asked_at));
  }

  auto tm = sm.NewManagerAt(in);
  auto own_meta = CompilerMetaData();
  own_meta.CurrentStage = stage;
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
  analyse();
  guard.Ended = _Progress == Progress::kRunning ? Progress::kDone : _Progress;
}

SPP_MOD_END
